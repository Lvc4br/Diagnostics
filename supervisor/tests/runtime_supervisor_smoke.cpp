#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "diagnostics/diagnostics.h"
#include <windows.h>
#include <filesystem>
#include <fstream>
#include <string>
#include <iostream>
#include <array>
#include <algorithm>
#include <cstdint>

namespace fs = std::filesystem;
namespace {
#pragma pack(push, 1)
struct JournalFrame {
    std::uint32_t magic;
    std::uint16_t version;
    std::uint16_t type;
    std::uint32_t size;
    std::uint8_t instance_id[16];
    std::uint8_t session_id[16];
    std::uint64_t sequence;
    std::uint8_t event_id[16];
    std::uint64_t timestamp_utc_ms;
    std::uint32_t event_code;
    std::uint32_t severity;
    std::uint32_t operation_code;
    std::int32_t result_code;
    std::uint64_t duration_ms;
    std::uint32_t checksum;
};
#pragma pack(pop)
static_assert(sizeof(JournalFrame) == 104, "journal frame layout mismatch");

struct ChildProcess {
    PROCESS_INFORMATION info{};
};
bool start_supervisor(const std::wstring& executable, const std::wstring& pipe,
                      const fs::path& directory, ChildProcess& child) {
    std::wstring command = L"\"" + executable + L"\" \"" + pipe + L"\" \"" +
        directory.wstring() + L"\"";
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    return CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE,
        CREATE_NO_WINDOW, nullptr, nullptr, &startup, &child.info) != FALSE;
}
bool wait_pipe(const std::wstring& pipe, DWORD timeout_ms) {
    const ULONGLONG deadline = GetTickCount64() + timeout_ms;
    do {
        if (WaitNamedPipeW(pipe.c_str(), 50)) return true;
        Sleep(10);
    } while (GetTickCount64() < deadline);
    return false;
}
bool wait_journal_size(const fs::path& path, std::uintmax_t expected, DWORD timeout_ms) {
    const ULONGLONG deadline = GetTickCount64() + timeout_ms;
    do {
        std::error_code ec;
        if (fs::exists(path, ec) && !ec && fs::file_size(path, ec) == expected && !ec)
            return true;
        Sleep(20);
    } while (GetTickCount64() < deadline);
    return false;
}
void stop_child(ChildProcess& child) {
    if (child.info.hProcess) {
        TerminateProcess(child.info.hProcess, 90);
        WaitForSingleObject(child.info.hProcess, 2000);
        CloseHandle(child.info.hThread);
        CloseHandle(child.info.hProcess);
        child.info = {};
    }
}
bool initialize_runtime(const fs::path& runtime_dir, diag_handle& runtime) {
    const std::string app_id = "runtime-supervisor-replay-smoke";
    const std::string storage = runtime_dir.u8string();
    diag_config config{};
    config.struct_size = sizeof(config);
    config.abi_version = DIAG_ABI_VERSION_V1;
    config.application_id = app_id.data();
    config.application_id_size = static_cast<std::uint32_t>(app_id.size());
    config.storage_directory = storage.data();
    config.storage_directory_size = static_cast<std::uint32_t>(storage.size());
    return diag_initialize(&config, &runtime) == DIAG_OK;
}
bool configure_runtime(diag_handle runtime, const std::wstring& pipe) {
    std::string pipe_utf8;
    pipe_utf8.reserve(pipe.size());
    for (wchar_t ch : pipe) pipe_utf8.push_back(static_cast<char>(ch));
    return diag_supervisor_configure(runtime, pipe_utf8.data(),
        static_cast<std::uint32_t>(pipe_utf8.size())) == DIAG_OK;
}
bool emit_and_flush(diag_handle runtime, std::uint32_t event_code) {
    diag_event event{};
    event.struct_size = sizeof(event);
    event.event_code = event_code;
    event.severity = DIAG_SEVERITY_INFO;
    std::uint64_t event_id = 0;
    const auto emitted = diag_emit_event(runtime, &event, &event_id);
    return emitted == DIAG_S_ACCEPTED && diag_flush(runtime, 5000) == DIAG_OK;
}
bool wait_supervisor_normal(diag_handle runtime, DWORD timeout_ms) {
    const ULONGLONG deadline = GetTickCount64() + timeout_ms;
    do {
        diag_status status{};
        status.struct_size = sizeof(status);
        if (diag_get_status(runtime, &status) == DIAG_OK &&
            status.supervisor_state == DIAG_STATE_NORMAL) return true;
        Sleep(20);
    } while (GetTickCount64() < deadline);
    return false;
}
bool validate_journal(const fs::path& path) {
    std::error_code ec;
    if (!fs::exists(path, ec) || ec || fs::file_size(path, ec) != 2 * sizeof(JournalFrame) || ec)
        return false;
    std::ifstream input(path, std::ios::binary);
    JournalFrame first{}, second{};
    if (!input.read(reinterpret_cast<char*>(&first), sizeof(first)) ||
        !input.read(reinterpret_cast<char*>(&second), sizeof(second))) return false;
    return first.sequence == 1 && second.sequence == 2 &&
        first.event_code == DIAG_EVENT_APP_START && second.event_code == DIAG_EVENT_OPERATION_START &&
        std::equal(std::begin(first.instance_id), std::end(first.instance_id), std::begin(second.instance_id)) &&
        std::equal(std::begin(first.event_id), std::end(first.event_id), std::begin(second.event_id)) == false;
}
}

int wmain(int argc, wchar_t** argv) {
    if (argc != 3) return 2;
    SetEnvironmentVariableW(L"DIAG_SUPERVISOR_TRACE", L"1");
    const std::wstring pipe_name = L"\\\\.\\pipe\\Diagnostics.replay." +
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

    ChildProcess first_supervisor{};
    if (!start_supervisor(argv[1], pipe_name, supervisor_dir, first_supervisor) ||
        !wait_pipe(pipe_name, 5000)) {
        stop_child(first_supervisor);
        return 4;
    }
    diag_handle runtime = nullptr;
    if (!initialize_runtime(runtime_dir, runtime) || !configure_runtime(runtime, pipe_name) ||
        !emit_and_flush(runtime, DIAG_EVENT_APP_START) || !wait_supervisor_normal(runtime, 5000) ||
        !wait_journal_size(supervisor_dir / L"supervisor-events.bin", sizeof(JournalFrame), 3000)) {
        if (runtime) diag_shutdown(&runtime, 5000);
        stop_child(first_supervisor);
        return 5;
    }

    // Simulate Supervisor loss after event 1 is durably stored.
    stop_child(first_supervisor);
    if (!emit_and_flush(runtime, DIAG_EVENT_OPERATION_START) ||
        diag_shutdown(&runtime, 5000) != DIAG_OK) {
        if (runtime) diag_shutdown(&runtime, 5000);
        return 6;
    }

    // Restart both components. Runtime must discover high-water 1 and replay
    // only event 2; the Supervisor journal must contain exactly two frames.
    ChildProcess restarted_supervisor{};
    const bool supervisor_started =
        start_supervisor(argv[1], pipe_name, supervisor_dir, restarted_supervisor) &&
        wait_pipe(pipe_name, 5000);
    const bool runtime_reopened = supervisor_started && initialize_runtime(runtime_dir, runtime);
    const bool runtime_configured = runtime_reopened && configure_runtime(runtime, pipe_name);
    const bool journal_replayed = runtime_configured &&
        wait_journal_size(supervisor_dir / L"supervisor-events.bin", 2 * sizeof(JournalFrame), 7000);
    const bool supervisor_confirmed = journal_replayed && wait_supervisor_normal(runtime, 2000);
    if (!supervisor_confirmed) {
        std::error_code diagnostic_ec;
        const auto journal_bytes = fs::exists(supervisor_dir / L"supervisor-events.bin", diagnostic_ec) && !diagnostic_ec
            ? fs::file_size(supervisor_dir / L"supervisor-events.bin", diagnostic_ec) : 0;
        diag_status diagnostic_status{};
        diagnostic_status.struct_size = sizeof(diagnostic_status);
        if (runtime) diag_get_status(runtime, &diagnostic_status);
        std::wcerr << L"Replay phase failed: started=" << supervisor_started
                   << L", reopened=" << runtime_reopened << L", configured=" << runtime_configured
                   << L", journal_bytes=" << journal_bytes
                   << L", supervisor_state=" << diagnostic_status.supervisor_state
                   << L", persisted=" << diagnostic_status.persisted_events
                   << L", pending=" << diagnostic_status.pending_events << std::endl;
        std::ifstream trace(runtime_dir / L"supervisor-trace.log");
        std::string trace_line;
        while (std::getline(trace, trace_line)) std::wcerr << std::wstring(trace_line.begin(), trace_line.end()) << std::endl;
        if (runtime) diag_shutdown(&runtime, 5000);
        stop_child(restarted_supervisor);
        return 7;
    }

    const auto shutdown = diag_shutdown(&runtime, 5000);
    stop_child(restarted_supervisor);
    const bool journal_ok = validate_journal(supervisor_dir / L"supervisor-events.bin");
    if (shutdown != DIAG_OK || !journal_ok) {
        std::wcerr << L"Replay smoke failed: shutdown=" << shutdown
                   << L", journal_valid=" << journal_ok << std::endl;
        return 9;
    }
    return 0;
}
