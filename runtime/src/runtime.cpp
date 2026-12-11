#include "diagnostics/diagnostics.h"

#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <memory>
#include <limits>
#include <mutex>
#include <new>
#include <string>
#include <thread>
#include <array>
#include <algorithm>
#include <iterator>

#if defined(_WIN32)
  #define WIN32_LEAN_AND_MEAN
  #define NOMINMAX
  #include <windows.h>
  #include <objbase.h>
#else
  #include <fcntl.h>
  #include <unistd.h>
  #include <sys/file.h>
#endif

namespace fs = std::filesystem;
namespace {
constexpr std::size_t kQueueLimit = 1024;
constexpr std::uint32_t kFrameMagic = UINT32_C(0x47445445);
constexpr std::uint16_t kFrameVersion = 1;
#if defined(_WIN32)
constexpr std::uint32_t kSupervisorMagic = UINT32_C(0x47535044);
constexpr std::uint16_t kSupervisorVersion = 2;
constexpr std::uint16_t kSupervisorHello = 1, kSupervisorHelloAck = 2;
constexpr std::uint16_t kSupervisorEvent = 3, kSupervisorAck = 4;
#pragma pack(push, 1)
struct SupervisorFrame {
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
static_assert(sizeof(SupervisorFrame) == 104, "Supervisor protocol layout mismatch");
#endif
#pragma pack(push, 1)
struct DiskEvent {
    std::uint32_t magic;
    std::uint16_t version;
    std::uint16_t size;
    std::uint64_t sequence;
    std::uint64_t timestamp_utc_ms;
    std::uint32_t event_code;
    std::uint32_t severity;
    std::uint32_t operation_code;
    std::int32_t result_code;
    std::uint32_t flags;
    std::uint64_t duration_ms;
    std::uint8_t correlation_id[DIAG_CORRELATION_ID_SIZE];
    std::uint32_t checksum;
};
#pragma pack(pop)
std::uint32_t crc32(const std::uint8_t* data, std::size_t size) {
    std::uint32_t crc = UINT32_C(0xffffffff);
    for (std::size_t i = 0; i < size; ++i) {
        crc ^= data[i];
        for (unsigned bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ (UINT32_C(0xedb88320) & (0u - (crc & 1u)));
    }
    return ~crc;
}
bool valid_identifier(const char* p, std::uint32_t n) {
    if (!p || n == 0 || n > 64) return false;
    for (std::uint32_t i = 0; i < n; ++i) {
        const unsigned char c = static_cast<unsigned char>(p[i]);
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-')) return false;
    }
    return true;
}
bool sync_file(const fs::path& path) {
#if defined(_WIN32)
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    const BOOL ok = FlushFileBuffers(h);
    CloseHandle(h);
    return ok != FALSE;
#else
    const int fd = ::open(path.c_str(), O_RDONLY);
    if (fd < 0) return false;
    const int rc = ::fdatasync(fd);
    ::close(fd);
    return rc == 0;
#endif
}
#if defined(_WIN32)
std::uint32_t supervisor_crc32(const std::uint8_t* data, std::size_t size) {
    std::uint32_t crc = UINT32_C(0xffffffff);
    for (std::size_t i = 0; i < size; ++i) {
        crc ^= data[i];
        for (unsigned bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ (UINT32_C(0xedb88320) & (0u - (crc & 1u)));
    }
    return ~crc;
}
void finish_supervisor_frame(SupervisorFrame& frame) {
    frame.magic = kSupervisorMagic;
    frame.version = kSupervisorVersion;
    frame.size = sizeof(SupervisorFrame);
    frame.checksum = supervisor_crc32(reinterpret_cast<const std::uint8_t*>(&frame),
                                      offsetof(SupervisorFrame, checksum));
}
bool valid_supervisor_frame(const SupervisorFrame& frame, std::uint16_t type) {
    return frame.magic == kSupervisorMagic && frame.version == kSupervisorVersion &&
        frame.type == type && frame.size == sizeof(SupervisorFrame) &&
        frame.checksum == supervisor_crc32(reinterpret_cast<const std::uint8_t*>(&frame),
                                           offsetof(SupervisorFrame, checksum));
}
bool write_supervisor_exact(HANDLE pipe, const void* data, DWORD size) {
    const auto* bytes = static_cast<const std::uint8_t*>(data);
    DWORD offset = 0;
    while (offset < size) {
        DWORD written = 0;
        if (!WriteFile(pipe, bytes + offset, size - offset, &written, nullptr) || written == 0)
            return false;
        offset += written;
    }
    return true;
}
bool read_supervisor_exact(HANDLE pipe, void* data, DWORD size) {
    auto* bytes = static_cast<std::uint8_t*>(data);
    DWORD offset = 0;
    const ULONGLONG deadline = GetTickCount64() + 300;
    while (offset < size) {
        DWORD available = 0;
        if (!PeekNamedPipe(pipe, nullptr, 0, nullptr, &available, nullptr)) return false;
        if (available == 0) {
            if (GetTickCount64() >= deadline) return false;
            Sleep(5);
            continue;
        }
        const DWORD requested = (std::min)(available, size - offset);
        DWORD received = 0;
        if (!ReadFile(pipe, bytes + offset, requested, &received, nullptr) || received == 0)
            return false;
        offset += received;
    }
    return true;
}
bool supervisor_exchange(HANDLE pipe, SupervisorFrame& frame, std::uint16_t expected_reply,
                          std::uint64_t* reply_sequence = nullptr) {
    finish_supervisor_frame(frame);
    if (!write_supervisor_exact(pipe, &frame, sizeof(frame))) return false;
    SupervisorFrame reply{};
    if (!read_supervisor_exact(pipe, &reply, sizeof(reply)) ||
        !valid_supervisor_frame(reply, expected_reply)) return false;
    if (!std::equal(std::begin(reply.instance_id), std::end(reply.instance_id),
                    std::begin(frame.instance_id)) ||
        !std::equal(std::begin(reply.session_id), std::end(reply.session_id),
                    std::begin(frame.session_id))) return false;
    if (expected_reply == kSupervisorAck &&
        (reply.sequence != frame.sequence ||
         !std::equal(std::begin(reply.event_id), std::end(reply.event_id),
                     std::begin(frame.event_id)))) return false;
    if (reply_sequence) *reply_sequence = reply.sequence;
    return true;
}
bool forward_to_supervisor(const std::wstring& pipe_name,
                           const std::array<std::uint8_t, 16>& instance_id,
                           const DiskEvent& event, std::uint64_t* remote_high_water) {
    if (pipe_name.empty() || !remote_high_water) return false;
    bool available = false;
    const ULONGLONG deadline = GetTickCount64() + 300;
    do {
        if (WaitNamedPipeW(pipe_name.c_str(), 25)) { available = true; break; }
        const DWORD error = GetLastError();
        if (error != ERROR_FILE_NOT_FOUND && error != ERROR_SEM_TIMEOUT) return false;
        Sleep(5);
    } while (GetTickCount64() < deadline);
    if (!available) return false;
    HANDLE pipe = CreateFileW(pipe_name.c_str(), GENERIC_READ | GENERIC_WRITE, 0,
                              nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (pipe == INVALID_HANDLE_VALUE) return false;
    GUID session_guid{};
    bool ok = SUCCEEDED(CoCreateGuid(&session_guid));
    if (ok) {
        SupervisorFrame hello{};
        hello.type = kSupervisorHello;
        std::copy(instance_id.begin(), instance_id.end(), std::begin(hello.instance_id));
        std::memcpy(hello.session_id, &session_guid, sizeof(session_guid));
        ok = supervisor_exchange(pipe, hello, kSupervisorHelloAck, remote_high_water);
    }
    if (ok && *remote_high_water < event.sequence) {
        if (*remote_high_water == UINT64_MAX || *remote_high_water + 1 != event.sequence) {
            ok = false;
        } else {
            SupervisorFrame record{};
            record.type = kSupervisorEvent;
            record.sequence = event.sequence;
            std::copy(instance_id.begin(), instance_id.end(), std::begin(record.instance_id));
            std::memcpy(record.session_id, &session_guid, sizeof(session_guid));
            std::copy(instance_id.begin(), instance_id.end(), std::begin(record.event_id));
            std::uint64_t identity_tail = 0;
            std::memcpy(&identity_tail, instance_id.data() + 8, sizeof(identity_tail));
            identity_tail ^= event.sequence;
            std::memcpy(record.event_id + 8, &identity_tail, sizeof(identity_tail));
            record.timestamp_utc_ms = event.timestamp_utc_ms;
            record.event_code = event.event_code;
            record.severity = event.severity;
            record.operation_code = event.operation_code;
            record.result_code = event.result_code;
            record.duration_ms = event.duration_ms;
            ok = supervisor_exchange(pipe, record, kSupervisorAck);
        }
    }
    CloseHandle(pipe);
    return ok;
}
bool load_or_create_instance_id(const fs::path& directory,
                                std::array<std::uint8_t, 16>& instance_id) {
    const fs::path path = directory / L"runtime-instance.bin";
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ,
                              nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file != INVALID_HANDLE_VALUE) {
        GUID guid{};
        DWORD written = 0;
        const bool ok = SUCCEEDED(CoCreateGuid(&guid)) &&
            WriteFile(file, &guid, sizeof(guid), &written, nullptr) &&
            written == sizeof(guid) && FlushFileBuffers(file);
        if (ok) std::memcpy(instance_id.data(), &guid, sizeof(guid));
        CloseHandle(file);
        return ok;
    }
    if (GetLastError() != ERROR_FILE_EXISTS && GetLastError() != ERROR_ALREADY_EXISTS) return false;
    file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                       OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size{};
    DWORD read = 0;
    const bool ok = GetFileSizeEx(file, &size) && size.QuadPart == 16 &&
        ReadFile(file, instance_id.data(), 16, &read, nullptr) && read == 16;
    CloseHandle(file);
    if (!ok) return false;
    return std::any_of(instance_id.begin(), instance_id.end(), [](std::uint8_t b) { return b != 0; });
}
bool read_journal_event(const fs::path& journal, std::uint64_t sequence, DiskEvent& event) {
    if (sequence == 0 || sequence - 1 > (std::numeric_limits<std::uint64_t>::max)() / sizeof(DiskEvent))
        return false;
    std::ifstream in(journal, std::ios::binary);
    if (!in) return false;
    const auto offset = static_cast<std::streamoff>((sequence - 1) * sizeof(DiskEvent));
    in.seekg(offset);
    if (!in.read(reinterpret_cast<char*>(&event), sizeof(event))) return false;
    const auto checksum = crc32(reinterpret_cast<const std::uint8_t*>(&event),
                                offsetof(DiskEvent, checksum));
    return event.magic == kFrameMagic && event.version == kFrameVersion &&
        event.size == sizeof(DiskEvent) && event.sequence == sequence && event.checksum == checksum;
}
#endif

bool validate_event(const diag_event* e) {
    if (!e || e->struct_size < sizeof(diag_event) || e->event_code == 0 ||
        e->event_code > DIAG_EVENT_FATAL || e->operation_code > 9999 || e->severity < DIAG_SEVERITY_INFO ||
        e->severity > DIAG_SEVERITY_FATAL || (e->flags & ~DIAG_EVENT_FLAG_HAS_CORRELATION))
        return false;
    if (!(e->flags & DIAG_EVENT_FLAG_HAS_CORRELATION))
        for (std::uint8_t b : e->correlation_id) if (b != 0) return false;
    return true;
}
}
struct diag_runtime {
    std::mutex mutex;
    std::condition_variable cv;
    std::deque<DiskEvent> queue;
    fs::path journal;
    std::thread worker;
#if defined(_WIN32)
    std::wstring supervisor_pipe;
    std::array<std::uint8_t, 16> supervisor_instance_id{};
    std::uint32_t supervisor_state = DIAG_STATE_UNKNOWN;
    std::uint64_t supervisor_acked = 0;
    HANDLE lock_handle = INVALID_HANDLE_VALUE;
    OVERLAPPED lock_overlapped{};
#else
    int lock_fd = -1;
#endif
    std::uint64_t accepted = 0, persisted = 0;
    std::uint32_t state = DIAG_STATE_NORMAL;
    std::int32_t last_error = DIAG_OK;
    bool stopping = false, worker_done = false, storage_failed = false;
#if defined(_WIN32)
    bool supervisor_configurable = true;
#endif

    ~diag_runtime() {
#if defined(_WIN32)
        if (lock_handle != INVALID_HANDLE_VALUE) {
            UnlockFileEx(lock_handle, 0, 1, 0, &lock_overlapped);
            CloseHandle(lock_handle);
        }
#else
        if (lock_fd >= 0) {
            flock(lock_fd, LOCK_UN);
            ::close(lock_fd);
        }
#endif
    }
};
namespace {
bool acquire_journal_lock(diag_runtime* r) {
    fs::path lock_path = r->journal;
    lock_path += ".lock";
#if defined(_WIN32)
    r->lock_handle = CreateFileW(lock_path.c_str(), GENERIC_READ | GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (r->lock_handle == INVALID_HANDLE_VALUE) return false;
    if (!LockFileEx(r->lock_handle, LOCKFILE_EXCLUSIVE_LOCK | LOCKFILE_FAIL_IMMEDIATELY,
            0, 1, 0, &r->lock_overlapped)) {
        CloseHandle(r->lock_handle);
        r->lock_handle = INVALID_HANDLE_VALUE;
        return false;
    }
    return true;
#else
    r->lock_fd = ::open(lock_path.c_str(), O_CREAT | O_RDWR, 0600);
    if (r->lock_fd < 0) return false;
    if (flock(r->lock_fd, LOCK_EX | LOCK_NB) != 0) {
        ::close(r->lock_fd);
        r->lock_fd = -1;
        return false;
    }
    return true;
#endif
}

#if defined(_WIN32)
void trace_supervisor_attempt(diag_runtime* r, std::uint64_t sequence,
                              std::uint64_t remote_high_water, bool read_ok, bool acknowledged) {
    wchar_t enabled[2]{};
    if (GetEnvironmentVariableW(L"DIAG_SUPERVISOR_TRACE", enabled, 2) == 0) return;
    std::ofstream trace(r->journal.parent_path() / L"supervisor-trace.log", std::ios::app);
    if (trace) trace << "sequence=" << sequence << " remote_high_water=" << remote_high_water
                     << " read_ok=" << read_ok << " acknowledged=" << acknowledged << "\n";
}
#endif
void worker_main(diag_runtime* r) {
#if defined(_WIN32)
    auto next_supervisor_retry = std::chrono::steady_clock::time_point::min();
#endif
    for (;;) {
        DiskEvent event{};
        bool persist_new_event = false;
#if defined(_WIN32)
        bool replay_event = false;
        std::wstring pipe_name;
        std::array<std::uint8_t, 16> instance_id{};
        std::uint64_t replay_sequence = 0;
#endif
        {
            std::unique_lock<std::mutex> lock(r->mutex);
            r->cv.wait_for(lock, std::chrono::milliseconds(1000), [&] {
                if (!r->queue.empty() || r->stopping) return true;
#if defined(_WIN32)
                return !r->supervisor_pipe.empty() && r->supervisor_acked < r->persisted &&
                    std::chrono::steady_clock::now() >= next_supervisor_retry;
#else
                return false;
#endif
            });
            if (!r->queue.empty()) {
                event = r->queue.front();
                persist_new_event = true;
            } else if (r->stopping) {
                break;
#if defined(_WIN32)
            } else if (!r->supervisor_pipe.empty() && r->supervisor_acked < r->persisted) {
                replay_event = true;
                replay_sequence = r->supervisor_acked + 1;
                pipe_name = r->supervisor_pipe;
                instance_id = r->supervisor_instance_id;
#endif
            } else {
                continue;
            }
        }
        if (persist_new_event) {
            event.checksum = crc32(reinterpret_cast<const std::uint8_t*>(&event),
                                   offsetof(DiskEvent, checksum));
            bool ok = false;
            {
                std::ofstream out(r->journal, std::ios::binary | std::ios::app);
                if (out) {
                    out.write(reinterpret_cast<const char*>(&event), sizeof(event));
                    out.flush();
                    ok = static_cast<bool>(out);
                }
            }
            if (ok) ok = sync_file(r->journal);
            {
                std::lock_guard<std::mutex> lock(r->mutex);
                if (!ok) {
                    r->storage_failed = true;
                    r->state = DIAG_STATE_CRITICAL;
                    r->last_error = DIAG_E_STORAGE_UNAVAILABLE;
                    r->worker_done = true;
                    r->cv.notify_all();
                    return;
                }
                r->queue.pop_front();
                r->persisted = event.sequence;
                r->cv.notify_all();
            }
            continue;
        }
#if defined(_WIN32)
        if (replay_event) {
            bool read_ok = read_journal_event(r->journal, replay_sequence, event);
            std::uint64_t remote_high_water = 0;
            const bool acknowledged = read_ok &&
                forward_to_supervisor(pipe_name, instance_id, event, &remote_high_water);
            trace_supervisor_attempt(r, replay_sequence, remote_high_water, read_ok, acknowledged);
            std::lock_guard<std::mutex> lock(r->mutex);
            if (!read_ok) {
                r->state = DIAG_STATE_CRITICAL;
                r->last_error = DIAG_E_STORAGE_UNAVAILABLE;
                r->supervisor_state = DIAG_STATE_DEGRADED;
            } else if (remote_high_water > r->persisted) {
                r->state = DIAG_STATE_CRITICAL;
                r->last_error = DIAG_E_STORAGE_UNAVAILABLE;
                r->supervisor_state = DIAG_STATE_DEGRADED;
            } else if (acknowledged) {
                r->supervisor_acked = (std::max)(r->supervisor_acked,
                    (std::max)(remote_high_water, replay_sequence));
                r->supervisor_state = DIAG_STATE_NORMAL;
                next_supervisor_retry = std::chrono::steady_clock::time_point::min();
            } else {
                if (remote_high_water < replay_sequence - 1)
                    r->supervisor_acked = remote_high_water;
                r->supervisor_state = DIAG_STATE_DEGRADED;
                next_supervisor_retry = std::chrono::steady_clock::now() + std::chrono::milliseconds(1000);
            }
            if (!acknowledged || remote_high_water > r->persisted)
                next_supervisor_retry = std::chrono::steady_clock::now() + std::chrono::milliseconds(1000);
            r->cv.notify_all();
        }
#endif
    }
    std::lock_guard<std::mutex> lock(r->mutex);
    r->worker_done = true;
    r->cv.notify_all();
}
}
extern "C" {
diag_result DIAG_CALL diag_get_abi_version(std::uint32_t* version) {
    if (!version) return DIAG_E_INVALID_ARGUMENT;
    *version = DIAG_ABI_VERSION_V1;
    return DIAG_OK;
}
diag_result DIAG_CALL diag_initialize(const diag_config* config, diag_handle* out_handle) {
    if (!config || !out_handle) return DIAG_E_INVALID_ARGUMENT;
    *out_handle = nullptr;
    if (config->struct_size < sizeof(diag_config) || config->abi_version != DIAG_ABI_VERSION_V1 ||
        config->flags != 0 || config->reserved0 != 0 || config->reserved1 != 0 ||
        !valid_identifier(config->application_id, config->application_id_size) ||
        !config->storage_directory || config->storage_directory_size == 0 ||
        config->storage_directory_size > 32760) return DIAG_E_INVALID_ARGUMENT;
    try {
        const std::string dir_text(config->storage_directory, config->storage_directory_size);
        const fs::path directory = fs::u8path(dir_text);
        std::error_code ec;
        fs::create_directories(directory, ec);
        if (ec || !fs::is_directory(directory, ec) || ec) return DIAG_E_STORAGE_UNAVAILABLE;
        auto runtime = std::unique_ptr<diag_runtime>(new diag_runtime());
        runtime->journal = directory / "events.bin";
        if (!acquire_journal_lock(runtime.get())) return DIAG_E_STORAGE_UNAVAILABLE;
#if defined(_WIN32)
        if (!load_or_create_instance_id(directory, runtime->supervisor_instance_id))
            return DIAG_E_STORAGE_UNAVAILABLE;
#endif
        if (fs::exists(runtime->journal, ec) && !ec) {
            const auto bytes = fs::file_size(runtime->journal, ec);
            if (ec || bytes % sizeof(DiskEvent) != 0) return DIAG_E_STORAGE_UNAVAILABLE;
            std::ifstream in(runtime->journal, std::ios::binary);
            DiskEvent record{};
            std::uint64_t expected = 1;
            while (in.read(reinterpret_cast<char*>(&record), sizeof(record))) {
                const auto checksum = crc32(reinterpret_cast<const std::uint8_t*>(&record),
                                            offsetof(DiskEvent, checksum));
                if (record.magic != kFrameMagic || record.version != kFrameVersion ||
                    record.size != sizeof(DiskEvent) || record.sequence != expected ||
                    record.checksum != checksum) return DIAG_E_STORAGE_UNAVAILABLE;
                runtime->persisted = record.sequence;
                ++expected;
            }
            if (!in.eof()) return DIAG_E_STORAGE_UNAVAILABLE;
            runtime->accepted = runtime->persisted;
        } else if (ec) return DIAG_E_STORAGE_UNAVAILABLE;
        runtime->worker = std::thread(worker_main, runtime.get());
        *out_handle = runtime.release();
        return DIAG_OK;
    } catch (...) { return DIAG_E_INTERNAL; }
}
diag_result DIAG_CALL diag_supervisor_configure(diag_handle handle,
    const char* pipe_name_utf8, std::uint32_t pipe_name_size) {
    if (!handle || !pipe_name_utf8 || pipe_name_size == 0 || pipe_name_size > 512)
        return DIAG_E_INVALID_ARGUMENT;
#if defined(_WIN32)
    try {
        const int required = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
            pipe_name_utf8, static_cast<int>(pipe_name_size), nullptr, 0);
        if (required <= 0) return DIAG_E_INVALID_ARGUMENT;
        std::wstring pipe_name(static_cast<std::size_t>(required), L'\0');
        if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, pipe_name_utf8,
            static_cast<int>(pipe_name_size), pipe_name.data(), required) != required)
            return DIAG_E_INVALID_ARGUMENT;
        if (pipe_name.rfind(L"\\\\.\\pipe\\Diagnostics.", 0) != 0)
            return DIAG_E_INVALID_ARGUMENT;
        std::lock_guard<std::mutex> lock(handle->mutex);
        if (!handle->supervisor_configurable || handle->stopping || !handle->supervisor_pipe.empty())
            return DIAG_E_INVALID_ARGUMENT;
        handle->supervisor_pipe = std::move(pipe_name);
        handle->supervisor_acked = 0;
        handle->supervisor_state = DIAG_STATE_DEGRADED;
        handle->cv.notify_all();
        return DIAG_OK;
    } catch (...) { return DIAG_E_INTERNAL; }
#else
    (void)pipe_name_utf8; (void)pipe_name_size;
    return DIAG_E_UNSUPPORTED_VERSION;
#endif
}
diag_result DIAG_CALL diag_emit_event(diag_handle handle, const diag_event* event,
                                      std::uint64_t* out_event_id) {
    if (!handle || !out_event_id || !validate_event(event)) return DIAG_E_INVALID_ARGUMENT;
    try {
        std::lock_guard<std::mutex> lock(handle->mutex);
        if (handle->stopping) return DIAG_S_ALREADY_STOPPING;
        if (handle->storage_failed) return DIAG_E_STORAGE_UNAVAILABLE;
        if (handle->queue.size() >= kQueueLimit) return DIAG_E_QUEUE_FULL;
        DiskEvent record{};
        record.magic = kFrameMagic; record.version = kFrameVersion;
        record.size = static_cast<std::uint16_t>(sizeof(DiskEvent));
        if (handle->accepted == std::numeric_limits<std::uint64_t>::max()) return DIAG_E_INTERNAL;
        record.sequence = handle->accepted + 1;
        record.timestamp_utc_ms = static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::system_clock::now().time_since_epoch()).count());
        record.event_code = event->event_code; record.severity = event->severity;
        record.operation_code = event->operation_code; record.result_code = event->result_code;
        record.flags = event->flags; record.duration_ms = event->duration_ms;
        std::memcpy(record.correlation_id, event->correlation_id, DIAG_CORRELATION_ID_SIZE);
        handle->queue.push_back(record);
#if defined(_WIN32)
        handle->supervisor_configurable = false;
#endif
        handle->accepted = record.sequence;
        *out_event_id = record.sequence;
        handle->cv.notify_one();
        return DIAG_S_ACCEPTED;
    } catch (...) { return DIAG_E_INTERNAL; }
}
diag_result DIAG_CALL diag_flush(diag_handle handle, std::uint32_t timeout_ms) {
    if (!handle) return DIAG_E_INVALID_ARGUMENT;
    try {
        std::unique_lock<std::mutex> lock(handle->mutex);
        const auto target = handle->accepted;
        const bool done = handle->cv.wait_for(lock, std::chrono::milliseconds(timeout_ms), [&] {
            return handle->persisted >= target || handle->storage_failed || handle->worker_done;
        });
        if (!done) return DIAG_E_TIMEOUT;
        return handle->persisted >= target ? DIAG_OK : DIAG_E_STORAGE_UNAVAILABLE;
    } catch (...) { return DIAG_E_INTERNAL; }
}
diag_result DIAG_CALL diag_get_status(diag_handle handle, diag_status* out_status) {
    if (!handle || !out_status || out_status->struct_size < sizeof(diag_status))
        return DIAG_E_INVALID_ARGUMENT;
    try {
        std::lock_guard<std::mutex> lock(handle->mutex);
        diag_status value{};
        value.struct_size = sizeof(diag_status);
        value.runtime_state = handle->state;
#if defined(_WIN32)
        value.supervisor_state = handle->supervisor_state;
#else
        value.supervisor_state = DIAG_STATE_UNKNOWN;
#endif
        value.accepted_events = handle->accepted;
        value.pending_events = handle->accepted - handle->persisted;
        value.persisted_events = handle->persisted;
        value.last_error = handle->last_error;
        *out_status = value;
        return DIAG_OK;
    } catch (...) { return DIAG_E_INTERNAL; }
}
diag_result DIAG_CALL diag_shutdown(diag_handle* handle, std::uint32_t timeout_ms) {
    if (!handle || !*handle) return DIAG_E_INVALID_ARGUMENT;
    diag_runtime* r = *handle;
    {
        std::lock_guard<std::mutex> lock(r->mutex);
        r->stopping = true;
        r->cv.notify_all();
    }
    const diag_result flushed = diag_flush(r, timeout_ms);
    if (flushed != DIAG_OK) return flushed;
    if (r->worker.joinable()) r->worker.join();
    delete r;
    *handle = nullptr;
    return DIAG_OK;
}
}
