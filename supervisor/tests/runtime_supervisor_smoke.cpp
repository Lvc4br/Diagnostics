#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "diagnostics/diagnostics.h"
#include <windows.h>
#include <filesystem>
#include <string>
#include <iostream>

namespace fs = std::filesystem;

int wmain(int argc, wchar_t** argv) {
    if (argc != 3) return 2;
    const std::wstring pipe_name = L"\\\\.\\pipe\\Diagnostics.runtime." +
        std::to_wstring(GetCurrentProcessId()) + L"." + std::to_wstring(GetTickCount64());
    const fs::path root(argv[2]);
    const fs::path runtime_dir = root / L"runtime";
    const fs::path supervisor_dir = root / L"supervisor";
    std::error_code ec;
    fs::remove_all(root, ec);
    fs::create_directories(runtime_dir, ec);
    if (ec) return 3;
    fs::create_directories(supervisor_dir, ec);
    if (ec) return 3;

    std::wstring command = L"\"" + std::wstring(argv[1]) + L"\" \"" +
        pipe_name + L"\" \"" + supervisor_dir.wstring() + L"\" --once";
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE,
                        CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process)) {
        std::wcerr << L"Supervisor launch failed: " << GetLastError() << std::endl;
        return 4;
    }

    bool pipe_ready = false;
    const ULONGLONG pipe_deadline = GetTickCount64() + 5000;
    do {
        if (WaitNamedPipeW(pipe_name.c_str(), 50)) { pipe_ready = true; break; }
        Sleep(10);
    } while (GetTickCount64() < pipe_deadline);
    if (!pipe_ready) {
        TerminateProcess(process.hProcess, 11);
        CloseHandle(process.hThread); CloseHandle(process.hProcess);
        return 5;
    }

    const std::string app_id = "runtime-supervisor-smoke";
    const std::string storage = runtime_dir.u8string();
    diag_config config{};
    config.struct_size = sizeof(config);
    config.abi_version = DIAG_ABI_VERSION_V1;
    config.application_id = app_id.data();
    config.application_id_size = static_cast<std::uint32_t>(app_id.size());
    config.storage_directory = storage.data();
    config.storage_directory_size = static_cast<std::uint32_t>(storage.size());

    diag_handle runtime = nullptr;
    diag_result result = diag_initialize(&config, &runtime);
    if (result != DIAG_OK) {
        TerminateProcess(process.hProcess, 10);
        CloseHandle(process.hThread); CloseHandle(process.hProcess);
        return 5;
    }
    const std::string pipe_utf8(pipe_name.begin(), pipe_name.end());
    result = diag_supervisor_configure(runtime, pipe_utf8.data(),
        static_cast<std::uint32_t>(pipe_utf8.size()));
    diag_event event{};
    event.struct_size = sizeof(event);
    event.event_code = DIAG_EVENT_APP_START;
    event.severity = DIAG_SEVERITY_INFO;
    std::uint64_t event_id = 0;
    if (result == DIAG_OK)
        result = diag_emit_event(runtime, &event, &event_id);
    if (result == DIAG_S_ACCEPTED) result = diag_flush(runtime, 5000);

    bool supervisor_acked = false;
    if (result == DIAG_OK) {
        const ULONGLONG deadline = GetTickCount64() + 5000;
        do {
            diag_status status{};
            status.struct_size = sizeof(status);
            if (diag_get_status(runtime, &status) == DIAG_OK &&
                status.supervisor_state == DIAG_STATE_NORMAL) {
                supervisor_acked = true;
                break;
            }
            Sleep(20);
        } while (GetTickCount64() < deadline);
    }
    const diag_result shutdown_result = diag_shutdown(&runtime, 5000);
    const DWORD waited = WaitForSingleObject(process.hProcess, 5000);
    DWORD exit_code = 99;
    GetExitCodeProcess(process.hProcess, &exit_code);
    CloseHandle(process.hThread); CloseHandle(process.hProcess);

    const fs::path supervisor_journal = supervisor_dir / L"supervisor-events.bin";
    const auto bytes = fs::exists(supervisor_journal) ? fs::file_size(supervisor_journal) : 0;
    if (result != DIAG_OK || !supervisor_acked || shutdown_result != DIAG_OK ||
        waited != WAIT_OBJECT_0 || exit_code != 0 || bytes != 104) {
        std::wcerr << L"Runtime-Supervisor E2E failed: result=" << result
                   << L", acked=" << supervisor_acked << L", shutdown=" << shutdown_result
                   << L", wait=" << waited << L", supervisor_exit=" << exit_code
                   << L", journal_bytes=" << bytes << std::endl;
        return 6;
    }
    return 0;
}
