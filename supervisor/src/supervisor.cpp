#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <sddl.h>
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <iterator>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
namespace {
constexpr std::uint32_t kMagic = 0x47535044u;
constexpr std::uint16_t kVersion = 2;
constexpr std::uint16_t kHello = 1, kHelloAck = 2, kEvent = 3, kAck = 4;
#pragma pack(push, 1)
struct Frame {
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
static_assert(sizeof(Frame) == 104, "wire frame layout changed");
std::uint32_t crc32(const std::uint8_t* p, std::size_t n) {
    std::uint32_t crc = 0xffffffffu;
    for (std::size_t i = 0; i < n; ++i) {
        crc ^= p[i];
        for (int bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}
bool nonzero(const std::uint8_t* p, std::size_t n) {
    return std::any_of(p, p + n, [](std::uint8_t b) { return b != 0; });
}
bool read_exact(HANDLE h, void* out, DWORD bytes) {
    auto* p = static_cast<std::uint8_t*>(out);
    DWORD done = 0;
    while (done < bytes) {
        DWORD got = 0;
        if (!ReadFile(h, p + done, bytes - done, &got, nullptr) || got == 0) return false;
        done += got;
    }
    return true;
}
bool write_exact(HANDLE h, const void* data, DWORD bytes) {
    const auto* p = static_cast<const std::uint8_t*>(data);
    DWORD done = 0;
    while (done < bytes) {
        DWORD sent = 0;
        if (!WriteFile(h, p + done, bytes - done, &sent, nullptr) || sent == 0) return false;
        done += sent;
    }
    return true;
}
bool token_sid(HANDLE token, std::vector<std::uint8_t>& storage, PSID& sid) {
    DWORD needed = 0;
    GetTokenInformation(token, TokenUser, nullptr, 0, &needed);
    if (needed == 0) return false;
    storage.resize(needed);
    if (!GetTokenInformation(token, TokenUser, storage.data(), needed, &needed)) return false;
    sid = reinterpret_cast<TOKEN_USER*>(storage.data())->User.Sid;
    return IsValidSid(sid) != FALSE;
}
bool same_user_client(HANDLE pipe) {
    DWORD client_pid = 0;
    if (!GetNamedPipeClientProcessId(pipe, &client_pid) || client_pid == 0) return false;
    HANDLE client_process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, client_pid);
    if (!client_process) return false;
    HANDLE process_token = nullptr, client_token = nullptr;
    const bool opened_tokens = OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &process_token) &&
        OpenProcessToken(client_process, TOKEN_QUERY, &client_token);
    CloseHandle(client_process);
    if (!opened_tokens) {
        if (process_token) CloseHandle(process_token);
        if (client_token) CloseHandle(client_token);
        return false;
    }
    std::vector<std::uint8_t> a, b;
    PSID sid_a = nullptr, sid_b = nullptr;
    const bool ok = token_sid(process_token, a, sid_a) && token_sid(client_token, b, sid_b)
                    && EqualSid(sid_a, sid_b);
    CloseHandle(client_token);
    CloseHandle(process_token);
    return ok;
}
bool valid_frame(const Frame& f, std::uint16_t type) {
    return f.magic == kMagic && f.version == kVersion && f.type == type &&
        f.size == sizeof(Frame) &&
        f.checksum == crc32(reinterpret_cast<const std::uint8_t*>(&f), offsetof(Frame, checksum));
}
struct JournalState {
    std::array<std::uint8_t, 16> instance_id{};
    std::uint64_t high_water = 0;
    Frame last_event{};
    bool has_instance = false;
};
bool valid_event_identity(const Frame& event) {
    std::uint64_t expected_tail = 0;
    std::memcpy(&expected_tail, event.instance_id + 8, sizeof(expected_tail));
    expected_tail ^= event.sequence;
    return std::equal(std::begin(event.instance_id), std::end(event.instance_id),
                      std::begin(event.event_id)) &&
        std::memcmp(event.event_id + 8, &expected_tail, sizeof(expected_tail)) == 0;
}
bool same_event_payload(const Frame& a, const Frame& b) {
    return a.sequence == b.sequence &&
        std::equal(std::begin(a.instance_id), std::end(a.instance_id), std::begin(b.instance_id)) &&
        std::equal(std::begin(a.event_id), std::end(a.event_id), std::begin(b.event_id)) &&
        a.timestamp_utc_ms == b.timestamp_utc_ms && a.event_code == b.event_code &&
        a.severity == b.severity && a.operation_code == b.operation_code &&
        a.result_code == b.result_code && a.duration_ms == b.duration_ms;
}
bool load_journal_state(const fs::path& path, JournalState& state) {
    if (!fs::exists(path)) return true;
    std::error_code ec;
    const auto bytes = fs::file_size(path, ec);
    if (ec || bytes % sizeof(Frame) != 0) return false;
    std::ifstream input(path, std::ios::binary);
    if (!input) return false;
    Frame event{};
    std::uint64_t expected = 1;
    while (input.read(reinterpret_cast<char*>(&event), sizeof(event))) {
        if (!valid_frame(event, kEvent) || event.sequence != expected ||
            !nonzero(event.instance_id, sizeof(event.instance_id)) ||
            !nonzero(event.session_id, sizeof(event.session_id)) ||
            !nonzero(event.event_id, sizeof(event.event_id)) || !valid_event_identity(event) ||
            event.event_code < 1 || event.event_code > 7 || event.severity < 1 ||
            event.severity > 4 || event.operation_code > 9999) return false;
        if (!state.has_instance) {
            std::copy(std::begin(event.instance_id), std::end(event.instance_id), state.instance_id.begin());
            state.has_instance = true;
        } else if (!std::equal(std::begin(event.instance_id), std::end(event.instance_id),
                               state.instance_id.begin())) return false;
        state.high_water = event.sequence;
        state.last_event = event;
        ++expected;
    }
    return input.eof();
}
bool run_session(HANDLE pipe, HANDLE journal, JournalState& state) {
    if (!same_user_client(pipe)) { std::wcerr << L"reject: client SID check\\n"; return false; }
    Frame hello{};
    if (!read_exact(pipe, &hello, sizeof(hello))) { std::wcerr << L"reject: HELLO read\\n"; return false; }
    if (!valid_frame(hello, kHello)) { std::wcerr << L"reject: HELLO frame/version/CRC\\n"; return false; }
    if (!nonzero(hello.instance_id, sizeof(hello.instance_id)) ||
        !nonzero(hello.session_id, sizeof(hello.session_id))) { std::wcerr << L"reject: HELLO identity\\n"; return false; }
    if (state.has_instance &&
        !std::equal(std::begin(hello.instance_id), std::end(hello.instance_id), state.instance_id.begin())) {
        std::wcerr << L"reject: Runtime identity mismatch\\n"; return false;
    }
    if (!state.has_instance) {
        std::copy(std::begin(hello.instance_id), std::end(hello.instance_id), state.instance_id.begin());
        state.has_instance = true;
    }
    Frame response{};
    response.magic = kMagic; response.version = kVersion; response.type = kHelloAck;
    response.size = sizeof(Frame);
    response.sequence = state.high_water;
    std::copy(std::begin(hello.instance_id), std::end(hello.instance_id), std::begin(response.instance_id));
    std::copy(std::begin(hello.session_id), std::end(hello.session_id), std::begin(response.session_id));
    response.checksum = crc32(reinterpret_cast<const std::uint8_t*>(&response), offsetof(Frame, checksum));
    if (!write_exact(pipe, &response, sizeof(response))) { std::wcerr << L"reject: HELLO_ACK write\\n"; return false; }

    for (;;) {
        Frame event{};
        if (!read_exact(pipe, &event, sizeof(event))) return true; // client disconnected
        if (!valid_frame(event, kEvent)) { std::wcerr << L"reject: EVENT frame/version/CRC\\n"; return false; }
        if (!std::equal(std::begin(event.instance_id), std::end(event.instance_id), std::begin(hello.instance_id)) ||
            !std::equal(std::begin(event.session_id), std::end(event.session_id), std::begin(hello.session_id))) {
            std::wcerr << L"reject: EVENT session identity\\n"; return false;
        }
        if (!nonzero(event.event_id, sizeof(event.event_id)) || !valid_event_identity(event)) {
            std::wcerr << L"reject: EVENT stable ID\\n"; return false;
        }
        if (event.event_code < 1 || event.event_code > 7 || event.severity < 1 || event.severity > 4 ||
            event.operation_code > 9999) { std::wcerr << L"reject: EVENT allowlist\\n"; return false; }

        if (event.sequence == state.high_water && state.high_water != 0) {
            if (!same_event_payload(event, state.last_event)) return false;
        } else {
            if (state.high_water == UINT64_MAX || event.sequence != state.high_water + 1) { std::wcerr << L"reject: EVENT sequence\\n"; return false; }
            DWORD written = 0;
            if (!WriteFile(journal, &event, sizeof(event), &written, nullptr) || written != sizeof(event) ||
                !FlushFileBuffers(journal)) { std::wcerr << L"reject: journal write/flush\\n"; return false; }
            state.high_water = event.sequence;
            state.last_event = event;
        }
        Frame ack{};
        ack.magic = kMagic; ack.version = kVersion; ack.type = kAck; ack.size = sizeof(Frame);
        ack.sequence = event.sequence;
        std::copy(std::begin(event.event_id), std::end(event.event_id), std::begin(ack.event_id));
        std::copy(std::begin(event.instance_id), std::end(event.instance_id), std::begin(ack.instance_id));
        std::copy(std::begin(event.session_id), std::end(event.session_id), std::begin(ack.session_id));
        ack.checksum = crc32(reinterpret_cast<const std::uint8_t*>(&ack), offsetof(Frame, checksum));
        if (!write_exact(pipe, &ack, sizeof(ack))) { std::wcerr << L"reject: ACK write\\n"; return false; }
    }
}
}
int wmain(int argc, wchar_t** argv) {
    if (argc < 3 || argc > 4) {
        std::wcerr << L"usage: diagnostics_supervisor <local-pipe-name> <storage-directory> [--once]\n";
        return 2;
    }
    const std::wstring pipe_name = argv[1];
    if (pipe_name.rfind(L"\\\\.\\pipe\\Diagnostics.", 0) != 0) {
        std::wcerr << L"pipe name must use the local Diagnostics namespace\n";
        return 2;
    }
    const fs::path directory(argv[2]);
    std::error_code ec;
    fs::create_directories(directory, ec);
    if (ec) return 3;
    const fs::path journal_path = directory / L"supervisor-events.bin";
    JournalState journal_state{};
    if (!load_journal_state(journal_path, journal_state)) return 4;
    HANDLE journal = CreateFileW(journal_path.c_str(), GENERIC_WRITE | FILE_APPEND_DATA, FILE_SHARE_READ, nullptr,
        OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (journal == INVALID_HANDLE_VALUE) return 4;

    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) { CloseHandle(journal); return 5; }
    std::vector<std::uint8_t> sid_storage;
    PSID sid = nullptr;
    if (!token_sid(token, sid_storage, sid)) { CloseHandle(token); CloseHandle(journal); return 5; }
    LPWSTR sid_text = nullptr;
    if (!ConvertSidToStringSidW(sid, &sid_text)) { CloseHandle(token); CloseHandle(journal); return 5; }
    const std::wstring sddl = L"D:P(A;;GA;;;" + std::wstring(sid_text) + L")";
    LocalFree(sid_text);
    CloseHandle(token);
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(sddl.c_str(), SDDL_REVISION_1,
        &descriptor, nullptr)) { CloseHandle(journal); return 5; }
    SECURITY_ATTRIBUTES sa{sizeof(sa), descriptor, FALSE};
    const bool once = argc == 4 && std::wstring(argv[3]) == L"--once";
    int accepted = 0;
    do {
        HANDLE pipe = CreateNamedPipeW(pipe_name.c_str(), PIPE_ACCESS_DUPLEX,
            PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS,
            1, sizeof(Frame), sizeof(Frame), 5000, &sa);
        if (pipe == INVALID_HANDLE_VALUE) break;
        const BOOL connected = ConnectNamedPipe(pipe, nullptr) ? TRUE :
            (GetLastError() == ERROR_PIPE_CONNECTED ? TRUE : FALSE);
        if (connected && run_session(pipe, journal, journal_state)) ++accepted;
        FlushFileBuffers(pipe);
        DisconnectNamedPipe(pipe);
        CloseHandle(pipe);
        if (once) break;
    } while (true);
    LocalFree(descriptor);
    CloseHandle(journal);
    return accepted > 0 ? 0 : 6;
}
