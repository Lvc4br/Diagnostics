#pragma once

#if defined(_WIN32)

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <cstddef>
#include <cstdint>

namespace diagnostics::ipc::bootstrap {

constexpr std::size_t kLaunchSecretSize = 32;

// Starts a child suspended, assigns it to a kill-on-close Job Object, then
// resumes it. A random local Named Pipe (current-user DACL, remote clients
// rejected) carries the launch secret only after the server verifies that the
// connected client PID is the child PID. No secret is placed in argv,
// environment variables, or files. The caller owns all three returned handles.
bool launch_child_with_secret(
    const wchar_t* executable_path,
    const wchar_t* additional_arguments,
    std::uint8_t launch_secret[kLaunchSecretSize],
    HANDLE* out_process,
    HANDLE* out_job,
    HANDLE* out_bootstrap_pipe,
    DWORD* out_win32_error = nullptr,
    const char** out_failure_stage = nullptr) noexcept;

} // namespace diagnostics::ipc::bootstrap

#endif
