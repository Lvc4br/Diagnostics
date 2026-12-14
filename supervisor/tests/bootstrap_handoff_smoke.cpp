#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include "ipc_crypto.h"
#include "supervisor_bootstrap.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <iostream>
#include <string>

namespace {
constexpr std::size_t kSecretSize = diagnostics::ipc::bootstrap::kLaunchSecretSize;
constexpr char kTranscript[] = "Diagnostics bootstrap named-pipe smoke v1";

bool read_exact(HANDLE handle, std::uint8_t* bytes, DWORD size) {
    DWORD offset = 0;
    while (offset < size) {
        DWORD received = 0;
        if (!ReadFile(handle, bytes + offset, size - offset, &received, nullptr) || received == 0)
            return false;
        offset += received;
    }
    return true;
}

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

bool read_exact_overlapped(HANDLE handle, std::uint8_t* bytes, DWORD size, DWORD timeout_ms) {
    DWORD offset = 0;
    while (offset < size) {
        OVERLAPPED operation{};
        operation.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (operation.hEvent == nullptr) return false;
        DWORD received = 0;
        BOOL ok = ReadFile(handle, bytes + offset, size - offset, &received, &operation);
        if (!ok && GetLastError() == ERROR_IO_PENDING) {
            const DWORD wait = WaitForSingleObject(operation.hEvent, timeout_ms);
            if (wait == WAIT_OBJECT_0)
                ok = GetOverlappedResult(handle, &operation, &received, FALSE);
            else {
                CancelIoEx(handle, &operation);
                ok = FALSE;
            }
        }
        CloseHandle(operation.hEvent);
        if (!ok || received == 0) return false;
        offset += received;
    }
    return true;
}

int child_main(int argc, wchar_t** argv) {
    if (argc != 4 || std::wstring(argv[1]) != L"--diagnostics-bootstrap-pipe" ||
        std::wstring(argv[3]) != L"--child") return 20;

    const std::wstring pipe_name(argv[2]);
    if (!WaitNamedPipeW(pipe_name.c_str(), 5000)) return 21;
    HANDLE pipe = CreateFileW(pipe_name.c_str(), GENERIC_READ | GENERIC_WRITE,
        0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (pipe == INVALID_HANDLE_VALUE) return 22;

    std::array<std::uint8_t, kSecretSize> secret{};
    std::array<std::uint8_t, diagnostics::ipc::crypto::kSha256Size> proof{};
    if (!read_exact(pipe, secret.data(), static_cast<DWORD>(secret.size()))) {
        SecureZeroMemory(secret.data(), secret.size());
        CloseHandle(pipe);
        return 23;
    }

    const bool ok = diagnostics::ipc::crypto::hmac_sha256(
        secret.data(), secret.size(),
        reinterpret_cast<const std::uint8_t*>(kTranscript),
        sizeof(kTranscript) - 1, proof.data());
    SecureZeroMemory(secret.data(), secret.size());
    if (!ok) {
        CloseHandle(pipe);
        return 24;
    }

    const bool sent = write_exact(pipe, proof.data(), static_cast<DWORD>(proof.size()));
    SecureZeroMemory(proof.data(), proof.size());
    CloseHandle(pipe);
    return sent ? 0 : 25;
}

} // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc > 1 && std::wstring(argv[1]) == L"--diagnostics-bootstrap-pipe")
        return child_main(argc, argv);

    std::array<wchar_t, 32768> executable{};
    const DWORD executable_length = GetModuleFileNameW(
        nullptr, executable.data(), static_cast<DWORD>(executable.size()));
    if (executable_length == 0 || executable_length >= executable.size()) return 1;

    std::array<std::uint8_t, kSecretSize> secret{};
    std::array<std::uint8_t, diagnostics::ipc::crypto::kSha256Size> expected{};
    std::array<std::uint8_t, diagnostics::ipc::crypto::kSha256Size> actual{};

    // Invalid inputs must fail closed and clear every provided output.
    secret.fill(0xaa);
    HANDLE rejected_process = reinterpret_cast<HANDLE>(static_cast<std::uintptr_t>(1));
    HANDLE rejected_job = reinterpret_cast<HANDLE>(static_cast<std::uintptr_t>(1));
    HANDLE rejected_pipe = reinterpret_cast<HANDLE>(static_cast<std::uintptr_t>(1));
    if (diagnostics::ipc::bootstrap::launch_child_with_secret(
            L"relative\\supervisor.exe", L"--child", secret.data(),
            &rejected_process, &rejected_job, &rejected_pipe) ||
        rejected_process != nullptr || rejected_job != nullptr || rejected_pipe != nullptr ||
        !std::all_of(secret.begin(), secret.end(), [](std::uint8_t b) { return b == 0; }))
        return 2;

    secret.fill(0xaa);
    rejected_process = reinterpret_cast<HANDLE>(static_cast<std::uintptr_t>(1));
    rejected_pipe = reinterpret_cast<HANDLE>(static_cast<std::uintptr_t>(1));
    if (diagnostics::ipc::bootstrap::launch_child_with_secret(
            executable.data(), L"--child", secret.data(),
            &rejected_process, nullptr, &rejected_pipe) ||
        rejected_process != nullptr || rejected_pipe != nullptr ||
        !std::all_of(secret.begin(), secret.end(), [](std::uint8_t b) { return b == 0; }))
        return 3;

    secret.fill(0xaa);
    rejected_process = reinterpret_cast<HANDLE>(static_cast<std::uintptr_t>(1));
    rejected_job = reinterpret_cast<HANDLE>(static_cast<std::uintptr_t>(1));
    if (diagnostics::ipc::bootstrap::launch_child_with_secret(
            executable.data(), L"--child", secret.data(),
            &rejected_process, &rejected_job, nullptr) ||
        rejected_process != nullptr || rejected_job != nullptr ||
        !std::all_of(secret.begin(), secret.end(), [](std::uint8_t b) { return b == 0; }))
        return 4;

    HANDLE child_process = nullptr;
    HANDLE child_job = nullptr;
    HANDLE bootstrap_pipe = nullptr;
    DWORD launch_error = ERROR_SUCCESS;
    const char* launch_stage = nullptr;
    const bool launched = diagnostics::ipc::bootstrap::launch_child_with_secret(
        executable.data(), L"--child", secret.data(),
        &child_process, &child_job, &bootstrap_pipe, &launch_error, &launch_stage);
    if (!launched) {
        std::cerr << "Bootstrap launch failed; Win32 error=" << GetLastError()
                  << "; stage=" << (launch_stage ? launch_stage : "unknown")
                  << "; reported_error=" << launch_error << "\n";
        return 5;
    }

    const bool expected_ok = diagnostics::ipc::crypto::hmac_sha256(
        secret.data(), secret.size(),
        reinterpret_cast<const std::uint8_t*>(kTranscript),
        sizeof(kTranscript) - 1, expected.data());
    SecureZeroMemory(secret.data(), secret.size());

    const bool proof_received = expected_ok &&
        read_exact_overlapped(bootstrap_pipe, actual.data(),
            static_cast<DWORD>(actual.size()), 5000);
    CloseHandle(bootstrap_pipe);

    const DWORD wait = WaitForSingleObject(child_process, 5000);
    DWORD exit_code = STILL_ACTIVE;
    const bool exited = wait == WAIT_OBJECT_0 &&
        GetExitCodeProcess(child_process, &exit_code) && exit_code == 0;
    CloseHandle(child_process);
    if (child_job != nullptr) CloseHandle(child_job);

    const bool match = proof_received && exited &&
        diagnostics::ipc::crypto::constant_time_equal(
            expected.data(), actual.data(), expected.size());
    SecureZeroMemory(expected.data(), expected.size());
    SecureZeroMemory(actual.data(), actual.size());
    if (!match) {
        std::cerr << "Named-pipe bootstrap proof failed; proof_received=" << proof_received
                  << "; child_exited=" << exited << "; child_exit_code=" << exit_code << "\n";
        return 6;
    }
    std::cout << "PID-verified named-pipe bootstrap smoke passed\n";
    return 0;
}
