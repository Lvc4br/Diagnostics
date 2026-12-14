#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include "supervisor_bootstrap.h"
#include "ipc_crypto.h"

#include <array>
#include <cwchar>
#include <string>
#include <vector>

namespace diagnostics::ipc::bootstrap {
namespace {

bool is_absolute_path(const wchar_t* path) noexcept {
    if (path == nullptr || path[0] == L'\0') return false;
    if (path[0] == L'\\' && path[1] == L'\\') return true;
    return ((path[0] >= L'A' && path[0] <= L'Z') ||
            (path[0] >= L'a' && path[0] <= L'z')) &&
           path[1] == L':' && (path[2] == L'\\' || path[2] == L'/');
}

bool inheritable_handle(HANDLE handle) noexcept {
    DWORD flags = 0;
    return handle != nullptr && handle != INVALID_HANDLE_VALUE &&
           GetHandleInformation(handle, &flags) &&
           (flags & HANDLE_FLAG_INHERIT) != 0;
}

void close_if_valid(HANDLE& handle) noexcept {
    if (handle != nullptr && handle != INVALID_HANDLE_VALUE) CloseHandle(handle);
    handle = nullptr;
}

bool write_secret(HANDLE pipe, const std::uint8_t* secret) noexcept {
    DWORD offset = 0;
    while (offset < kLaunchSecretSize) {
        DWORD written = 0;
        if (!WriteFile(pipe, secret + offset,
                       static_cast<DWORD>(kLaunchSecretSize - offset),
                       &written, nullptr) || written == 0) return false;
        offset += written;
    }
    return true;
}

} // namespace

bool launch_child_with_secret(
    const wchar_t* executable_path,
    const wchar_t* additional_arguments,
    HANDLE child_stdout,
    HANDLE child_stderr,
    std::uint8_t launch_secret[kLaunchSecretSize],
    HANDLE* out_process,
    HANDLE* out_job,
    DWORD* out_win32_error,
    const char** out_failure_stage) noexcept {
    if (out_win32_error != nullptr) *out_win32_error = ERROR_SUCCESS;
    if (out_failure_stage != nullptr) *out_failure_stage = nullptr;
    if (out_process != nullptr) *out_process = nullptr;
    if (out_job != nullptr) *out_job = nullptr;
    if (out_process == nullptr || out_job == nullptr) {
        if (launch_secret != nullptr) SecureZeroMemory(launch_secret, kLaunchSecretSize);
        return false;
    }
    if (launch_secret == nullptr || !is_absolute_path(executable_path) ||
        !inheritable_handle(child_stdout) || !inheritable_handle(child_stderr)) {
        if (launch_secret != nullptr) SecureZeroMemory(launch_secret, kLaunchSecretSize);
        return false;
    }
    SecureZeroMemory(launch_secret, kLaunchSecretSize);

    HANDLE secret_read = nullptr;
    HANDLE secret_write = nullptr;
    HANDLE process_handle = nullptr;
    HANDLE thread_handle = nullptr;
    HANDLE job_handle = nullptr;
    PPROC_THREAD_ATTRIBUTE_LIST attributes = nullptr;
    std::vector<std::uint8_t> attribute_storage;
    bool success = false;
    const char* failure_stage = "argument_validation";

    SECURITY_ATTRIBUTES pipe_attributes{sizeof(pipe_attributes), nullptr, TRUE};
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION job_limits{};
    job_limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    failure_stage = "CreateJobObjectW";
    job_handle = CreateJobObjectW(nullptr, nullptr);
    if (job_handle == nullptr) goto cleanup;
    failure_stage = "SetInformationJobObject";
    if (!SetInformationJobObject(job_handle, JobObjectExtendedLimitInformation,
            &job_limits, sizeof(job_limits))) goto cleanup;

    failure_stage = "CreatePipe";
    if (!CreatePipe(&secret_read, &secret_write, &pipe_attributes, 0)) goto cleanup;
    failure_stage = "SetHandleInformation";
    if (!SetHandleInformation(secret_write, HANDLE_FLAG_INHERIT, 0)) goto cleanup;
    failure_stage = "BCryptGenRandom";
    if (!diagnostics::ipc::crypto::random_bytes(launch_secret, kLaunchSecretSize)) goto cleanup;

    {
        SIZE_T attribute_bytes = 0;
        failure_stage = "InitializeProcThreadAttributeList(size)";
        InitializeProcThreadAttributeList(nullptr, 1, 0, &attribute_bytes);
        if (attribute_bytes == 0) goto cleanup;
        try {
            attribute_storage.resize(attribute_bytes);
        } catch (...) {
            goto cleanup;
        }
        attributes = reinterpret_cast<PPROC_THREAD_ATTRIBUTE_LIST>(attribute_storage.data());
        failure_stage = "InitializeProcThreadAttributeList";
        if (!InitializeProcThreadAttributeList(attributes, 1, 0, &attribute_bytes)) {
            attributes = nullptr;
            goto cleanup;
        }
    }

    {
        HANDLE inherited_handles[] = {secret_read, child_stdout, child_stderr};
        failure_stage = "UpdateProcThreadAttribute(HANDLE_LIST)";
        if (!UpdateProcThreadAttribute(
                attributes, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                inherited_handles, sizeof(inherited_handles), nullptr, nullptr)) {
            goto cleanup;
        }
    }

    {
        std::wstring command_line;
        try {
            command_line.reserve(std::wcslen(executable_path) +
                (additional_arguments ? std::wcslen(additional_arguments) : 0) + 4);
            command_line.push_back(L'"');
            command_line.append(executable_path);
            command_line.push_back(L'"');
            if (additional_arguments != nullptr && additional_arguments[0] != L'\0') {
                command_line.push_back(L' ');
                command_line.append(additional_arguments);
            }
        } catch (...) {
            goto cleanup;
        }
        std::vector<wchar_t> mutable_command;
        try {
            mutable_command.assign(command_line.begin(), command_line.end());
            mutable_command.push_back(L'\0');
        } catch (...) {
            goto cleanup;
        }

        STARTUPINFOEXW startup{};
        startup.StartupInfo.cb = sizeof(startup);
        startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
        startup.StartupInfo.hStdInput = secret_read;
        startup.StartupInfo.hStdOutput = child_stdout;
        startup.StartupInfo.hStdError = child_stderr;
        startup.lpAttributeList = attributes;

        PROCESS_INFORMATION process{};
        failure_stage = "CreateProcessW";
        if (!CreateProcessW(executable_path, mutable_command.data(), nullptr, nullptr,
                TRUE, EXTENDED_STARTUPINFO_PRESENT | CREATE_NO_WINDOW | CREATE_SUSPENDED,
                nullptr, nullptr, &startup.StartupInfo, &process)) {
            goto cleanup;
        }
        process_handle = process.hProcess;
        thread_handle = process.hThread;
    }

    failure_stage = "AssignProcessToJobObject";
    if (!AssignProcessToJobObject(job_handle, process_handle)) goto cleanup;
    // Do not let the child execute or spawn descendants before job containment is active.
    failure_stage = "ResumeThread";
    if (ResumeThread(thread_handle) == static_cast<DWORD>(-1)) goto cleanup;
    close_if_valid(thread_handle);
    close_if_valid(secret_read);
    failure_stage = "write_secret_pipe";
    if (!write_secret(secret_write, launch_secret)) {
        TerminateProcess(process_handle, 0xD1A6);
        WaitForSingleObject(process_handle, 1000);
        goto cleanup;
    }
    close_if_valid(secret_write);
    close_if_valid(thread_handle);
    *out_process = process_handle;
    *out_job = job_handle;
    process_handle = nullptr;
    job_handle = nullptr;
    success = true;

cleanup:
    const DWORD failure_error = success ? ERROR_SUCCESS : GetLastError();
    close_if_valid(secret_read);
    close_if_valid(secret_write);
    close_if_valid(thread_handle);
    if (process_handle != nullptr) {
        TerminateProcess(process_handle, 0xD1A6);
        WaitForSingleObject(process_handle, 1000);
        close_if_valid(process_handle);
    }
    // Closing the job terminates any child still assigned to it.
    close_if_valid(job_handle);
    if (attributes != nullptr) DeleteProcThreadAttributeList(attributes);
    SecureZeroMemory(attribute_storage.data(), attribute_storage.size());
    if (!success) {
        SecureZeroMemory(launch_secret, kLaunchSecretSize);
        if (out_win32_error != nullptr)
            *out_win32_error = failure_error == ERROR_SUCCESS ? ERROR_GEN_FAILURE : failure_error;
        if (out_failure_stage != nullptr) *out_failure_stage = failure_stage;
        SetLastError(failure_error == ERROR_SUCCESS ? ERROR_GEN_FAILURE : failure_error);
    }
    return success;
}

} // namespace diagnostics::ipc::bootstrap
