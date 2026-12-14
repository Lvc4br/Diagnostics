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

    SECURITY_ATTRIBUTES inheritable{sizeof(inheritable), nullptr, TRUE};
    HANDLE output_read = nullptr, output_write = nullptr;
    HANDLE null_handle = CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
        &inheritable, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (null_handle == INVALID_HANDLE_VALUE ||
        !CreatePipe(&output_read, &output_write, &inheritable, 0)) {
        if (output_read) CloseHandle(output_read);
        if (output_write) CloseHandle(output_write);
        if (null_handle != INVALID_HANDLE_VALUE) CloseHandle(null_handle);
        return 1;
    }
    if (!SetHandleInformation(output_read, HANDLE_FLAG_INHERIT, 0)) {
        CloseHandle(output_read); CloseHandle(output_write); CloseHandle(null_handle);
        return 2;
    }

    std::array<wchar_t, 32768> executable{};
    const DWORD executable_length = GetModuleFileNameW(
        nullptr, executable.data(), static_cast<DWORD>(executable.size()));
    if (executable_length == 0 || executable_length >= executable.size()) {
        CloseHandle(output_read); CloseHandle(output_write); CloseHandle(null_handle);
        return 3;
    }

    std::array<std::uint8_t, kSecretSize> secret{};
    std::array<std::uint8_t, diagnostics::ipc::crypto::kSha256Size> expected{};
    std::array<std::uint8_t, diagnostics::ipc::crypto::kSha256Size> actual{};

    // Invalid inputs fail closed; the helper assigns a suspended child to a kill-on-close job before resume. Header is self-contained; process and Job handles are caller-owned.
    secret.fill(0xaa);
    HANDLE rejected_process = reinterpret_cast<HANDLE>(static_cast<std::uintptr_t>(1));
    HANDLE rejected_job = reinterpret_cast<HANDLE>(static_cast<std::uintptr_t>(1));
    if (diagnostics::ipc::bootstrap::launch_child_with_secret(
            L"relative\\\\supervisor.exe", L"", output_write, null_handle,
            secret.data(), &rejected_process, &rejected_job) ||
        rejected_process != nullptr || rejected_job != nullptr ||
        !std::all_of(secret.begin(), secret.end(), [](std::uint8_t b) { return b == 0; })) {
        CloseHandle(output_read); CloseHandle(output_write); CloseHandle(null_handle);
        return 4;
    }

    secret.fill(0xaa);
    rejected_process = reinterpret_cast<HANDLE>(static_cast<std::uintptr_t>(1));
    rejected_job = reinterpret_cast<HANDLE>(static_cast<std::uintptr_t>(1));
    if (diagnostics::ipc::bootstrap::launch_child_with_secret(
            executable.data(), L"", output_write, nullptr,
            secret.data(), &rejected_process, &rejected_job) ||
        rejected_process != nullptr || rejected_job != nullptr ||
        !std::all_of(secret.begin(), secret.end(), [](std::uint8_t b) { return b == 0; })) {
        CloseHandle(output_read); CloseHandle(output_write); CloseHandle(null_handle);
        return 5;
    }

    secret.fill(0xaa);
    rejected_process = reinterpret_cast<HANDLE>(static_cast<std::uintptr_t>(1));
    if (diagnostics::ipc::bootstrap::launch_child_with_secret(
            executable.data(), L"", output_write, null_handle,
            secret.data(), &rejected_process, nullptr) ||
        rejected_process != nullptr ||
        !std::all_of(secret.begin(), secret.end(), [](std::uint8_t b) { return b == 0; })) {
        CloseHandle(output_read); CloseHandle(output_write); CloseHandle(null_handle);
        return 6;
    }

    HANDLE child_process = nullptr;
    HANDLE child_job = nullptr;
    DWORD launch_error = ERROR_SUCCESS;
    const char* launch_stage = nullptr;
    const bool launched = diagnostics::ipc::bootstrap::launch_child_with_secret(
        executable.data(), L"--child", output_write, null_handle,
        secret.data(), &child_process, &child_job, &launch_error, &launch_stage);
    CloseHandle(output_write);
    CloseHandle(null_handle);
    if (!launched) {
        const DWORD error = GetLastError();
        std::cerr << "Bootstrap launch failed; Win32 error=" << error
                  << "; stage=" << (launch_stage ? launch_stage : "unknown")
                  << "; reported_error=" << launch_error << "\\n";
        CloseHandle(output_read);
        return 4;
    }

    const bool expected_ok = diagnostics::ipc::crypto::hmac_sha256(
        secret.data(), secret.size(),
        reinterpret_cast<const std::uint8_t*>(kTranscript),
        sizeof(kTranscript) - 1, expected.data());
    SecureZeroMemory(secret.data(), secret.size());

    const bool proof_received = expected_ok &&
        read_exact_timeout(output_read, actual.data(), static_cast<DWORD>(actual.size()), 3000);
    CloseHandle(output_read);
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
        std::cerr << "Inherited-handle secret handoff smoke failed\n";
        return 5;
    }
    std::cout << "Inherited-handle secret handoff smoke passed\n";
    return 0;
}
