#pragma once

#if defined(_WIN32)

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <cstddef>
#include <cstdint>

namespace diagnostics::ipc::bootstrap {

constexpr std::size_t kLaunchSecretSize = 32;

// Starts an explicitly named executable and delivers a fresh 32-byte secret
// only through the child's inherited standard-input pipe. The child stdout and
// stderr handles must be valid and inheritable. The returned process handle is
// owned by the caller. The caller owns and must clear launch_secret.
bool launch_child_with_secret(
    const wchar_t* executable_path,
    const wchar_t* additional_arguments,
    HANDLE child_stdout,
    HANDLE child_stderr,
    std::uint8_t launch_secret[kLaunchSecretSize],
    HANDLE* out_process,
    HANDLE* out_job,
    DWORD* out_win32_error = nullptr,
    const char** out_failure_stage = nullptr) noexcept;

} // namespace diagnostics::ipc::bootstrap

#endif
