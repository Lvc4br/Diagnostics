#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include "ipc_crypto.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

namespace {
constexpr std::size_t kSecretSize = 32;
constexpr char kTranscript[] = "Diagnostics bootstrap handoff smoke v1";

bool write_exact(HANDLE handle, const std::uint8_t* bytes, DWORD size) {
    DWORD offset = 0;
    while (offset < size) {
        DWORD written = 0;
        if (!WriteFile(handle, bytes + offset, size - offset, &written, nullptr) || written == 0)
            return false;
        offset += written;
    }
    return true;
}

bool read_exact_timeout(HANDLE handle, std::uint8_t* bytes, DWORD size, DWORD timeout_ms) {
    DWORD offset = 0;
    const ULONGLONG deadline = GetTickCount64() + timeout_ms;
    while (offset < size) {
        DWORD available = 0;
        if (!PeekNamedPipe(handle, nullptr, 0, nullptr, &available, nullptr)) return false;
        if (available == 0) {
            if (GetTickCount64() >= deadline) return false;
            Sleep(5);
            continue;
        }
        DWORD received = 0;
        const DWORD request = (std::min)(available, size - offset);
        if (!ReadFile(handle, bytes + offset, request, &received, nullptr) || received == 0)
            return false;
        offset += received;
    }
    return true;
}

int child_main(int argc, wchar_t** argv) {
    if (argc != 2 || std::wstring(argv[1]) != L"--child") return 20;
    HANDLE input = GetStdHandle(STD_INPUT_HANDLE);
    HANDLE output = GetStdHandle(STD_OUTPUT_HANDLE);
    if (input == INVALID_HANDLE_VALUE || output == INVALID_HANDLE_VALUE ||
        input == nullptr || output == nullptr) return 21;

    std::array<std::uint8_t, kSecretSize> secret{};
    std::array<std::uint8_t, diagnostics::ipc::crypto::kSha256Size> proof{};
    DWORD received = 0;
    while (received < secret.size()) {
        DWORD count = 0;
        if (!ReadFile(input, secret.data() + received,
                      static_cast<DWORD>(secret.size() - received), &count, nullptr) || count == 0) {
            SecureZeroMemory(secret.data(), secret.size());
            return 22;
        }
        received += count;
    }
    CloseHandle(input);

    const bool ok = diagnostics::ipc::crypto::hmac_sha256(
        secret.data(), secret.size(),
        reinterpret_cast<const std::uint8_t*>(kTranscript),
        sizeof(kTranscript) - 1, proof.data());
    SecureZeroMemory(secret.data(), secret.size());
    if (!ok) return 23;

    const bool sent = write_exact(output, proof.data(), static_cast<DWORD>(proof.size()));
    SecureZeroMemory(proof.data(), proof.size());
    CloseHandle(output);
    return sent ? 0 : 24;
}

} // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc > 1 && std::wstring(argv[1]) == L"--child") return child_main(argc, argv);

    std::array<std::uint8_t, kSecretSize> secret{};
    std::array<std::uint8_t, diagnostics::ipc::crypto::kSha256Size> expected{};
    std::array<std::uint8_t, diagnostics::ipc::crypto::kSha256Size> actual{};
    if (!diagnostics::ipc::crypto::random_bytes(secret.data(), secret.size())) return 1;
    if (!diagnostics::ipc::crypto::hmac_sha256(
            secret.data(), secret.size(),
            reinterpret_cast<const std::uint8_t*>(kTranscript),
            sizeof(kTranscript) - 1, expected.data())) {
        SecureZeroMemory(secret.data(), secret.size());
        return 2;
    }

    SECURITY_ATTRIBUTES inheritable{sizeof(inheritable), nullptr, TRUE};
    HANDLE secret_read = nullptr, secret_write = nullptr;
    HANDLE output_read = nullptr, output_write = nullptr;
    HANDLE null_handle = CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
        &inheritable, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (null_handle == INVALID_HANDLE_VALUE ||
        !CreatePipe(&secret_read, &secret_write, &inheritable, 0) ||
        !CreatePipe(&output_read, &output_write, &inheritable, 0)) {
        if (secret_read) CloseHandle(secret_read);
        if (secret_write) CloseHandle(secret_write);
        if (output_read) CloseHandle(output_read);
        if (output_write) CloseHandle(output_write);
        if (null_handle != INVALID_HANDLE_VALUE) CloseHandle(null_handle);
        SecureZeroMemory(secret.data(), secret.size());
        return 3;
    }
    if (!SetHandleInformation(secret_write, HANDLE_FLAG_INHERIT, 0) ||
        !SetHandleInformation(output_read, HANDLE_FLAG_INHERIT, 0)) {
        CloseHandle(secret_read); CloseHandle(secret_write);
        CloseHandle(output_read); CloseHandle(output_write); CloseHandle(null_handle);
        SecureZeroMemory(secret.data(), secret.size());
        return 4;
    }

    SIZE_T attribute_bytes = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &attribute_bytes);
    std::vector<std::uint8_t> attribute_storage(attribute_bytes);
    auto* attributes = reinterpret_cast<PPROC_THREAD_ATTRIBUTE_LIST>(attribute_storage.data());
    if (!InitializeProcThreadAttributeList(attributes, 1, 0, &attribute_bytes)) {
        CloseHandle(secret_read); CloseHandle(secret_write);
        CloseHandle(output_read); CloseHandle(output_write); CloseHandle(null_handle);
        SecureZeroMemory(secret.data(), secret.size());
        return 4;
    }

    HANDLE inherited_handles[] = {secret_read, output_write, null_handle};
    const bool attribute_ok = UpdateProcThreadAttribute(
        attributes, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
        inherited_handles, sizeof(inherited_handles), nullptr, nullptr) != FALSE;

    std::array<wchar_t, 32768> executable{};
    const DWORD executable_length = GetModuleFileNameW(nullptr, executable.data(),
                                                         static_cast<DWORD>(executable.size()));
    std::wstring command_line;
    if (executable_length == 0 || executable_length >= executable.size()) {
        DeleteProcThreadAttributeList(attributes);
        CloseHandle(secret_read); CloseHandle(secret_write);
        CloseHandle(output_read); CloseHandle(output_write); CloseHandle(null_handle);
        SecureZeroMemory(secret.data(), secret.size());
        return 5;
    }
    command_line = L"\"" + std::wstring(executable.data(), executable_length) + L"\" --child";
    std::vector<wchar_t> mutable_command(command_line.begin(), command_line.end());
    mutable_command.push_back(L'\0');

    STARTUPINFOEXW startup{};
    startup.StartupInfo.cb = sizeof(startup);
    startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    startup.StartupInfo.hStdInput = secret_read;
    startup.StartupInfo.hStdOutput = output_write;
    startup.StartupInfo.hStdError = null_handle;
    startup.lpAttributeList = attributes;

    PROCESS_INFORMATION process{};
    const BOOL created = attribute_ok && CreateProcessW(
        nullptr, mutable_command.data(), nullptr, nullptr, TRUE,
        EXTENDED_STARTUPINFO_PRESENT | CREATE_NO_WINDOW,
        nullptr, nullptr, &startup.StartupInfo, &process);

    DeleteProcThreadAttributeList(attributes);
    CloseHandle(secret_read);
    CloseHandle(output_write);
    CloseHandle(null_handle);

    if (!created) {
        CloseHandle(secret_write); CloseHandle(output_read);
        SecureZeroMemory(secret.data(), secret.size());
        return 6;
    }

    const bool secret_sent = write_exact(secret_write, secret.data(),
                                         static_cast<DWORD>(secret.size()));
    CloseHandle(secret_write);
    SecureZeroMemory(secret.data(), secret.size());

    const bool proof_received = secret_sent &&
        read_exact_timeout(output_read, actual.data(), static_cast<DWORD>(actual.size()), 3000);
    CloseHandle(output_read);
    const DWORD wait = WaitForSingleObject(process.hProcess, 5000);
    DWORD exit_code = STILL_ACTIVE;
    const bool exited = wait == WAIT_OBJECT_0 &&
        GetExitCodeProcess(process.hProcess, &exit_code) && exit_code == 0;
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);

    const bool match = proof_received && exited &&
        diagnostics::ipc::crypto::constant_time_equal(
            expected.data(), actual.data(), expected.size());
    SecureZeroMemory(expected.data(), expected.size());
    SecureZeroMemory(actual.data(), actual.size());
    if (!match) {
        std::cerr << "Inherited-handle secret handoff smoke failed\n";
        return 7;
    }
    std::cout << "Inherited-handle secret handoff smoke passed\n";
    return 0;
}
