#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <sddl.h>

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

void close_if_valid(HANDLE& handle) noexcept {
    if (handle != nullptr && handle != INVALID_HANDLE_VALUE) CloseHandle(handle);
    handle = nullptr;
}

bool current_user_pipe_security(PSECURITY_DESCRIPTOR* descriptor) noexcept {
    if (descriptor == nullptr) return false;
    *descriptor = nullptr;
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return false;

    DWORD bytes = 0;
    GetTokenInformation(token, TokenUser, nullptr, 0, &bytes);
    if (bytes == 0) {
        CloseHandle(token);
        return false;
    }

    std::vector<std::uint8_t> token_user;
    try {
        token_user.resize(bytes);
    } catch (...) {
        CloseHandle(token);
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
        return false;
    }

    const bool token_ok = GetTokenInformation(token, TokenUser, token_user.data(), bytes, &bytes) != FALSE;
    CloseHandle(token);
    if (!token_ok) return false;

    LPWSTR sid_text = nullptr;
    auto* user = reinterpret_cast<TOKEN_USER*>(token_user.data());
    if (!ConvertSidToStringSidW(user->User.Sid, &sid_text)) return false;

    std::wstring sddl;
    try {
        sddl = L"D:P(A;;GA;;;";
        sddl += sid_text;
        sddl += L")";
    } catch (...) {
        LocalFree(sid_text);
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
        return false;
    }
    LocalFree(sid_text);
    return ConvertStringSecurityDescriptorToSecurityDescriptorW(
        sddl.c_str(), SDDL_REVISION_1, descriptor, nullptr) != FALSE;
}

bool make_pipe_name(std::wstring& name) noexcept {
    std::array<std::uint8_t, 16> random{};
    if (!diagnostics::ipc::crypto::random_bytes(random.data(), random.size())) return false;
    static constexpr wchar_t hex[] = L"0123456789abcdef";
    try {
        name = L"\\\\.\\pipe\\Diagnostics.Bootstrap.";
        for (const auto byte : random) {
            name.push_back(hex[(byte >> 4) & 0x0f]);
            name.push_back(hex[byte & 0x0f]);
        }
    } catch (...) {
        SecureZeroMemory(random.data(), random.size());
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
        return false;
    }
    SecureZeroMemory(random.data(), random.size());
    return true;
}

bool wait_overlapped(HANDLE pipe, OVERLAPPED& operation, DWORD timeout_ms,
                     DWORD* transferred) noexcept {
    const DWORD wait = WaitForSingleObject(operation.hEvent, timeout_ms);
    if (wait != WAIT_OBJECT_0) {
        CancelIoEx(pipe, &operation);
        return false;
    }
    return GetOverlappedResult(pipe, &operation, transferred, FALSE) != FALSE;
}

bool write_secret(HANDLE pipe, const std::uint8_t* secret) noexcept {
    DWORD offset = 0;
    while (offset < kLaunchSecretSize) {
        OVERLAPPED operation{};
        operation.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (operation.hEvent == nullptr) return false;
        DWORD written = 0;
        BOOL ok = WriteFile(pipe, secret + offset,
            static_cast<DWORD>(kLaunchSecretSize - offset), &written, &operation);
        if (!ok && GetLastError() == ERROR_IO_PENDING)
            ok = wait_overlapped(pipe, operation, 3000, &written) ? TRUE : FALSE;
        CloseHandle(operation.hEvent);
        if (!ok || written == 0) return false;
        offset += written;
    }
    return true;
}

} // namespace

bool launch_child_with_secret(
    const wchar_t* executable_path,
    const wchar_t* additional_arguments,
    std::uint8_t launch_secret[kLaunchSecretSize],
    HANDLE* out_process,
    HANDLE* out_job,
    HANDLE* out_bootstrap_pipe,
    DWORD* out_win32_error,
    const char** out_failure_stage) noexcept {

    if (out_win32_error != nullptr) *out_win32_error = ERROR_SUCCESS;
    if (out_failure_stage != nullptr) *out_failure_stage = nullptr;
    if (out_process != nullptr) *out_process = nullptr;
    if (out_job != nullptr) *out_job = nullptr;
    if (out_bootstrap_pipe != nullptr) *out_bootstrap_pipe = nullptr;

    if (out_process == nullptr || out_job == nullptr || out_bootstrap_pipe == nullptr ||
        launch_secret == nullptr || !is_absolute_path(executable_path)) {
        if (launch_secret != nullptr) SecureZeroMemory(launch_secret, kLaunchSecretSize);
        if (out_win32_error != nullptr) *out_win32_error = ERROR_INVALID_PARAMETER;
        if (out_failure_stage != nullptr) *out_failure_stage = "argument_validation";
        SetLastError(ERROR_INVALID_PARAMETER);
        return false;
    }
    SecureZeroMemory(launch_secret, kLaunchSecretSize);

    HANDLE pipe = INVALID_HANDLE_VALUE;
    HANDLE job = nullptr;
    HANDLE process_handle = nullptr;
    HANDLE thread_handle = nullptr;
    HANDLE connect_event = nullptr;
    PSECURITY_DESCRIPTOR pipe_descriptor = nullptr;
    bool success = false;
    DWORD failure_error = ERROR_SUCCESS;
    const char* failure_stage = "bootstrap_initialization";
    std::wstring pipe_name;
    std::vector<wchar_t> mutable_command;

    SECURITY_ATTRIBUTES pipe_attributes{sizeof(pipe_attributes), nullptr, FALSE};
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION job_limits{};
    job_limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;

    failure_stage = "CreateJobObjectW";
    job = CreateJobObjectW(nullptr, nullptr);
    if (job == nullptr) goto cleanup;

    failure_stage = "SetInformationJobObject";
    if (!SetInformationJobObject(job, JobObjectExtendedLimitInformation,
            &job_limits, sizeof(job_limits))) goto cleanup;

    failure_stage = "BCryptGenRandom(pipe_name)";
    if (!make_pipe_name(pipe_name)) goto cleanup;

    failure_stage = "current_user_pipe_security";
    if (!current_user_pipe_security(&pipe_descriptor)) goto cleanup;
    pipe_attributes.lpSecurityDescriptor = pipe_descriptor;

    failure_stage = "CreateNamedPipeW";
    pipe = CreateNamedPipeW(pipe_name.c_str(),
        PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED,
        PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS,
        1, 128, 128, 0, &pipe_attributes);
    LocalFree(pipe_descriptor);
    pipe_descriptor = nullptr;
    if (pipe == INVALID_HANDLE_VALUE) goto cleanup;

    failure_stage = "BCryptGenRandom(launch_secret)";
    if (!diagnostics::ipc::crypto::random_bytes(launch_secret, kLaunchSecretSize)) goto cleanup;

    try {
        std::wstring command_line;
        command_line.reserve(std::wcslen(executable_path) +
            (additional_arguments ? std::wcslen(additional_arguments) : 0) +
            pipe_name.size() + 64);
        command_line.push_back(L'"');
        command_line.append(executable_path);
        command_line.push_back(L'"');
        command_line.append(L" --diagnostics-bootstrap-pipe ");
        command_line.append(pipe_name);
        if (additional_arguments != nullptr && additional_arguments[0] != L'\0') {
            command_line.push_back(L' ');
            command_line.append(additional_arguments);
        }
        mutable_command.assign(command_line.begin(), command_line.end());
        mutable_command.push_back(L'\0');
    } catch (...) {
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
        failure_stage = "command_line_allocation";
        goto cleanup;
    }

    {
        STARTUPINFOW startup{};
        startup.cb = sizeof(startup);
        PROCESS_INFORMATION process{};
        failure_stage = "CreateProcessW";
        if (!CreateProcessW(executable_path, mutable_command.data(), nullptr, nullptr,
                FALSE, CREATE_NO_WINDOW | CREATE_SUSPENDED,
                nullptr, nullptr, &startup, &process)) goto cleanup;
        process_handle = process.hProcess;
        thread_handle = process.hThread;
    }

    failure_stage = "AssignProcessToJobObject";
    if (!AssignProcessToJobObject(job, process_handle)) goto cleanup;

    failure_stage = "ResumeThread";
    if (ResumeThread(thread_handle) == static_cast<DWORD>(-1)) goto cleanup;
    close_if_valid(thread_handle);

    connect_event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (connect_event == nullptr) {
        failure_stage = "CreateEventW(connect)";
        goto cleanup;
    }

    {
        OVERLAPPED connect{};
        connect.hEvent = connect_event;
        failure_stage = "ConnectNamedPipe";
        BOOL connected = ConnectNamedPipe(pipe, &connect);
        if (!connected) {
            const DWORD error = GetLastError();
            if (error == ERROR_PIPE_CONNECTED) {
                connected = TRUE;
            } else if (error == ERROR_IO_PENDING) {
                DWORD transferred = 0;
                connected = wait_overlapped(pipe, connect, 5000, &transferred) ? TRUE : FALSE;
            }
        }
        if (!connected) goto cleanup;
    }
    close_if_valid(connect_event);

    {
        DWORD client_pid = 0;
        failure_stage = "GetNamedPipeClientProcessId";
        if (!GetNamedPipeClientProcessId(pipe, &client_pid) ||
            client_pid != GetProcessId(process_handle)) {
            SetLastError(ERROR_ACCESS_DENIED);
            goto cleanup;
        }
    }

    failure_stage = "WriteFile(bootstrap_secret)";
    if (!write_secret(pipe, launch_secret)) goto cleanup;

    *out_process = process_handle;
    *out_job = job;
    *out_bootstrap_pipe = pipe;
    process_handle = nullptr;
    job = nullptr;
    pipe = INVALID_HANDLE_VALUE;
    success = true;

cleanup:
    failure_error = success ? ERROR_SUCCESS : GetLastError();
    close_if_valid(connect_event);
    if (pipe != INVALID_HANDLE_VALUE) close_if_valid(pipe);
    if (thread_handle != nullptr) close_if_valid(thread_handle);
    if (process_handle != nullptr) {
        TerminateProcess(process_handle, 0xD1A6);
        WaitForSingleObject(process_handle, 1000);
        close_if_valid(process_handle);
    }
    close_if_valid(job);
    if (pipe_descriptor != nullptr) LocalFree(pipe_descriptor);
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
