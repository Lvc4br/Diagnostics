#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cerrno>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>
#include <sqlite3.h>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#define DIAG_STRINGIZE_INNER(x) #x
#define DIAG_STRINGIZE(x) DIAG_STRINGIZE_INNER(x)
#if defined(_MSC_VER)
#define DIAG_COMPILER_VERSION "MSVC " DIAG_STRINGIZE(_MSC_VER)
#else
#define DIAG_COMPILER_VERSION "Windows C++ compiler"
#endif
#else
#include <fcntl.h>
#include <unistd.h>
#include <sys/file.h>
#include <signal.h>
#include <sys/wait.h>
#define DIAG_COMPILER_VERSION __VERSION__
#endif

namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

struct Event {
    std::uint64_t sequence;
    std::int64_t timestamp_ns;
    std::uint32_t event_code, severity, operation_code;
    std::int32_t result_code;
    std::uint64_t duration_ms;
};

static Event make_event(std::uint64_t n) {
    return {n, 1800000000000000000LL + static_cast<std::int64_t>(n),
            1001U + static_cast<std::uint32_t>(n % 17),
            1U + static_cast<std::uint32_t>(n % 4),
            200U + static_cast<std::uint32_t>(n % 11),
            n % 13 ? 0 : -7, n % 5000};
}

static std::uint32_t crc32(const unsigned char* data, std::size_t size) {
    std::uint32_t crc = 0xFFFFFFFFU;
    for (std::size_t i = 0; i < size; ++i) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ (0xEDB88320U & (0U - (crc & 1U)));
    }
    return ~crc;
}
static void put_u32(std::vector<unsigned char>& b, std::uint32_t v) {
    for (int i = 3; i >= 0; --i) b.push_back(static_cast<unsigned char>(v >> (i * 8)));
}
static void put_u64(std::vector<unsigned char>& b, std::uint64_t v) {
    for (int i = 7; i >= 0; --i) b.push_back(static_cast<unsigned char>(v >> (i * 8)));
}
static std::uint32_t get_u32(const unsigned char* p) {
    return (std::uint32_t(p[0]) << 24) | (std::uint32_t(p[1]) << 16) |
           (std::uint32_t(p[2]) << 8) | std::uint32_t(p[3]);
}
static std::uint64_t get_u64(const unsigned char* p) {
    std::uint64_t v = 0; for (int i = 0; i < 8; ++i) v = (v << 8) | p[i]; return v;
}
static std::vector<unsigned char> encode(const Event& e) {
    std::vector<unsigned char> b;
    b.reserve(52);
    b.insert(b.end(), {'D','G','E','1'});
    b.push_back(0); b.push_back(1);
    b.push_back(0); b.push_back(52);
    put_u64(b, e.sequence);
    put_u64(b, static_cast<std::uint64_t>(e.timestamp_ns));
    put_u32(b, e.event_code); put_u32(b, e.severity);
    put_u32(b, e.operation_code); put_u32(b, static_cast<std::uint32_t>(e.result_code));
    put_u64(b, e.duration_ms);
    put_u32(b, crc32(b.data(), b.size()));
    return b;
}

static bool durable_sync(const fs::path& path, bool inject_failure = false) {
    if (inject_failure) return false; // deterministic test hook; never enabled by benchmark callers
#ifdef _WIN32
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    const BOOL ok = FlushFileBuffers(h);
    CloseHandle(h);
    return ok != 0;
#else
    int fd = ::open(path.c_str(), O_RDWR);
    if (fd < 0) return false;
    const int rc = ::fdatasync(fd);
    ::close(fd);
    return rc == 0;
#endif
}
static double percentile_us(std::vector<double> v, double p) {
    if (v.empty()) return 0;
    std::sort(v.begin(), v.end());
    const auto idx = static_cast<std::size_t>(std::ceil(p * v.size())) - 1;
    return v[std::min(idx, v.size() - 1)];
}
static std::string result_json(const std::string& name, std::uint64_t count,
        std::uint64_t recovered, std::uintmax_t bytes, double seconds,
        const std::vector<double>& append_us, const std::vector<double>& durable_us,
        bool damaged) {
    std::ostringstream s;
    s << std::fixed << std::setprecision(3)
      << "{\"backend\":\"" << name << "\",\"events_written\":" << count
      << ",\"events_recovered\":" << recovered << ",\"bytes_total\":" << bytes
      << ",\"bytes_per_event\":" << (count ? double(bytes) / count : 0)
      << ",\"write_seconds\":" << seconds
      << ",\"events_per_second\":" << (seconds ? count / seconds : 0)
      << ",\"append_call_us_p50\":" << percentile_us(append_us, .50)
      << ",\"append_call_us_p95\":" << percentile_us(append_us, .95)
      << ",\"append_call_us_p99\":" << percentile_us(append_us, .99)
      << ",\"batch_durable_us_p50\":" << percentile_us(durable_us, .50)
      << ",\"batch_durable_us_p95\":" << percentile_us(durable_us, .95)
      << ",\"batch_durable_us_p99\":" << percentile_us(durable_us, .99)
      << ",\"damaged_tail_detected\":" << (damaged ? "true" : "false")
      << ",\"recovery_complete\":" << ((recovered == count && !damaged) ? "true" : "false") << "}";
    return s.str();
}

static bool recover_binary(const fs::path& path, std::uint64_t& count, bool& damaged, std::uint64_t first_sequence = 1) {
    std::ifstream in(path, std::ios::binary);
    count = 0; damaged = false;
    std::vector<unsigned char> b(52);
    while (true) {
        in.read(reinterpret_cast<char*>(b.data()), 52);
        const auto got = in.gcount();
        if (got == 0) break;
        if (got != 52 || std::string(b.begin(), b.begin() + 4) != "DGE1" ||
            b[4] != 0 || b[5] != 1 || b[6] != 0 || b[7] != 52) {
            damaged = true; break;
        }
        if (get_u32(b.data() + 48) != crc32(b.data(), 48) ||
            get_u64(b.data() + 8) != first_sequence + count) {
            damaged = true; break;
        }
        ++count;
    }
    return true;
}
static std::string json_event(const Event& e) {
    return "{\"sequence\":" + std::to_string(e.sequence) +
        ",\"timestamp_ns\":" + std::to_string(e.timestamp_ns) +
        ",\"event_code\":" + std::to_string(e.event_code) +
        ",\"severity\":" + std::to_string(e.severity) +
        ",\"operation_code\":" + std::to_string(e.operation_code) +
        ",\"result_code\":" + std::to_string(e.result_code) +
        ",\"duration_ms\":" + std::to_string(e.duration_ms) + "}\n";
}
static bool recover_jsonl(const fs::path& path, std::uint64_t& recovered, bool& damaged, std::uint64_t first_sequence = 1) {
    std::ifstream in(path, std::ios::binary);
    recovered = 0; damaged = false;
    std::string line;
    while (std::getline(in, line)) {
        if (in.eof()) { damaged = true; break; } // final record must end with newline
        const std::string key = "\"sequence\":";
        const auto pos = line.find(key);
        if (pos == std::string::npos) { damaged = true; break; }
        const auto begin = pos + key.size();
        const auto end = line.find(',', begin);
        if (end == std::string::npos || std::stoull(line.substr(begin, end - begin)) != first_sequence + recovered) {
            damaged = true; break;
        }
        ++recovered;
    }
    return !in.bad();
}

static bool run_file_backend(const fs::path& path, std::uint64_t count, std::uint64_t batch,
        bool binary, double& seconds, std::vector<double>& append_us,
        std::vector<double>& durable_us, std::uint64_t& recovered, bool& damaged) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    const auto start = Clock::now();
    for (std::uint64_t first = 1; first <= count; first += batch) {
        const auto end = std::min(count + 1, first + batch);
        for (auto n = first; n < end; ++n) {
            const Event e = make_event(n);
            const auto a = Clock::now();
            if (binary) {
                auto frame = encode(e);
                out.write(reinterpret_cast<const char*>(frame.data()), static_cast<std::streamsize>(frame.size()));
            } else {
                const auto line = json_event(e);
                out.write(line.data(), static_cast<std::streamsize>(line.size()));
            }
            append_us.push_back(std::chrono::duration<double, std::micro>(Clock::now() - a).count());
            if (!out) return false;
        }
        const auto d = Clock::now();
        out.flush();
        if (!out || !durable_sync(path)) return false;
        durable_us.push_back(std::chrono::duration<double, std::micro>(Clock::now() - d).count());
    }
    seconds = std::chrono::duration<double>(Clock::now() - start).count();
    out.close();
    if (binary) return recover_binary(path, recovered, damaged);
    std::ifstream in(path);
    std::string line; recovered = 0; damaged = false;
    while (std::getline(in, line)) {
        const std::string key = "\"sequence\":";
        const auto pos = line.find(key);
        if (pos == std::string::npos) { damaged = true; break; }
        const auto begin = pos + key.size();
        const auto end = line.find(',', begin);
        if (end == std::string::npos ||
            std::stoull(line.substr(begin, end - begin)) != recovered + 1) { damaged = true; break; }
        ++recovered;
    }
    return true;
}
static bool run_sqlite(const fs::path& path, std::uint64_t count, std::uint64_t batch,
        double& seconds, std::vector<double>& append_us, std::vector<double>& durable_us,
        std::uint64_t& recovered) {
    sqlite3* db = nullptr;
    if (sqlite3_open(path.string().c_str(), &db) != SQLITE_OK) { if (db) sqlite3_close(db); return false; }
    char* err = nullptr;
    const char* setup = "PRAGMA journal_mode=WAL; PRAGMA synchronous=FULL;"
        "CREATE TABLE events(sequence INTEGER PRIMARY KEY,timestamp_ns INTEGER NOT NULL,event_code INTEGER NOT NULL,"
        "severity INTEGER NOT NULL,operation_code INTEGER NOT NULL,result_code INTEGER NOT NULL,duration_ms INTEGER NOT NULL);";
    if (sqlite3_exec(db, setup, nullptr, nullptr, &err) != SQLITE_OK) {
        sqlite3_free(err); sqlite3_close(db); return false;
    }
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, "INSERT INTO events VALUES(?,?,?,?,?,?,?)", -1, &stmt, nullptr) != SQLITE_OK) {
        sqlite3_close(db); return false;
    }
    const auto start = Clock::now();
    for (std::uint64_t first = 1; first <= count; first += batch) {
        const auto end = std::min(count + 1, first + batch);
        if (sqlite3_exec(db, "BEGIN IMMEDIATE", nullptr, nullptr, &err) != SQLITE_OK) {
            sqlite3_free(err); sqlite3_finalize(stmt); sqlite3_close(db); return false;
        }
        for (auto n = first; n < end; ++n) {
            const Event e = make_event(n);
            const auto a = Clock::now();
            sqlite3_bind_int64(stmt, 1, static_cast<sqlite3_int64>(e.sequence));
            sqlite3_bind_int64(stmt, 2, e.timestamp_ns);
            sqlite3_bind_int(stmt, 3, static_cast<int>(e.event_code));
            sqlite3_bind_int(stmt, 4, static_cast<int>(e.severity));
            sqlite3_bind_int(stmt, 5, static_cast<int>(e.operation_code));
            sqlite3_bind_int(stmt, 6, e.result_code);
            sqlite3_bind_int64(stmt, 7, static_cast<sqlite3_int64>(e.duration_ms));
            const int rc = sqlite3_step(stmt);
            append_us.push_back(std::chrono::duration<double, std::micro>(Clock::now() - a).count());
            sqlite3_reset(stmt); sqlite3_clear_bindings(stmt);
            if (rc != SQLITE_DONE) {
                sqlite3_exec(db, "ROLLBACK", nullptr, nullptr, nullptr);
                sqlite3_finalize(stmt); sqlite3_close(db); return false;
            }
        }
        const auto d = Clock::now();
        if (sqlite3_exec(db, "COMMIT", nullptr, nullptr, &err) != SQLITE_OK) {
            sqlite3_free(err); sqlite3_finalize(stmt); sqlite3_close(db); return false;
        }
        durable_us.push_back(std::chrono::duration<double, std::micro>(Clock::now() - d).count());
    }
    seconds = std::chrono::duration<double>(Clock::now() - start).count();
    sqlite3_stmt* query = nullptr;
    if (sqlite3_prepare_v2(db, "SELECT COUNT(*) FROM events", -1, &query, nullptr) != SQLITE_OK) {
        sqlite3_finalize(stmt); sqlite3_close(db); return false;
    }
    recovered = sqlite3_step(query) == SQLITE_ROW ?
        static_cast<std::uint64_t>(sqlite3_column_int64(query, 0)) : 0;
    sqlite3_finalize(query); sqlite3_finalize(stmt);
    sqlite3_exec(db, "PRAGMA wal_checkpoint(TRUNCATE)", nullptr, nullptr, nullptr);
    sqlite3_close(db);
    return true;
}

static bool sqlite_integrity_check(const fs::path& path) {
    sqlite3* db = nullptr;
    if (sqlite3_open_v2(path.string().c_str(), &db, SQLITE_OPEN_READONLY, nullptr) != SQLITE_OK) {
        if (db) sqlite3_close(db);
        return false;
    }
    sqlite3_stmt* stmt = nullptr;
    bool ok = false;
    if (sqlite3_prepare_v2(db, "PRAGMA integrity_check", -1, &stmt, nullptr) == SQLITE_OK &&
        sqlite3_step(stmt) == SQLITE_ROW) {
        const auto* value = sqlite3_column_text(stmt, 0);
        ok = value && std::string(reinterpret_cast<const char*>(value)) == "ok";
    }
    if (stmt) sqlite3_finalize(stmt);
    sqlite3_close(db);
    return ok;
}




static bool append_locked_batch(const fs::path& journal, const fs::path& lock_path,
        const std::vector<unsigned char>& payload) {
#ifdef _WIN32
    HANDLE lock_handle = CreateFileW(lock_path.c_str(), GENERIC_READ | GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (lock_handle == INVALID_HANDLE_VALUE) return false;
    OVERLAPPED ov{};
    const DWORD wait_ms = 10000;
    const auto deadline = GetTickCount64() + wait_ms;
    bool locked = false;
    do {
        if (LockFileEx(lock_handle, LOCKFILE_EXCLUSIVE_LOCK | LOCKFILE_FAIL_IMMEDIATELY,
                0, 1, 0, &ov)) { locked = true; break; }
        if (GetLastError() != ERROR_LOCK_VIOLATION) break;
        Sleep(10);
    } while (GetTickCount64() < deadline);
    if (!locked) { CloseHandle(lock_handle); return false; }
    HANDLE file = CreateFileW(journal.c_str(), FILE_APPEND_DATA | GENERIC_READ,
        FILE_SHARE_READ, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    bool ok = file != INVALID_HANDLE_VALUE;
    std::size_t offset = 0;
    while (ok && offset < payload.size()) {
        DWORD written = 0;
        const DWORD chunk = static_cast<DWORD>(std::min<std::size_t>(
            payload.size() - offset, 0x7fffffff));
        ok = WriteFile(file, payload.data() + offset, chunk, &written, nullptr) != 0 && written > 0;
        offset += written;
    }
    if (ok) ok = FlushFileBuffers(file) != 0;
    if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
    UnlockFileEx(lock_handle, 0, 1, 0, &ov);
    CloseHandle(lock_handle);
    return ok;
#else
    const int lock_fd = ::open(lock_path.c_str(), O_CREAT | O_RDWR, 0600);
    if (lock_fd < 0) return false;
    const auto deadline = Clock::now() + std::chrono::seconds(10);
    bool locked = false;
    do {
        if (::flock(lock_fd, LOCK_EX | LOCK_NB) == 0) { locked = true; break; }
        if (errno != EWOULDBLOCK && errno != EAGAIN && errno != EINTR) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    } while (Clock::now() < deadline);
    if (!locked) { ::close(lock_fd); return false; }
    const int fd = ::open(journal.c_str(), O_CREAT | O_WRONLY | O_APPEND, 0600);
    bool ok = fd >= 0;
    std::size_t offset = 0;
    while (ok && offset < payload.size()) {
        const ssize_t written = ::write(fd, payload.data() + offset, payload.size() - offset);
        if (written < 0 && errno == EINTR) continue;
        if (written <= 0) { ok = false; break; }
        offset += static_cast<std::size_t>(written);
    }
    if (ok) ok = ::fdatasync(fd) == 0;
    if (fd >= 0) ::close(fd);
    ::flock(lock_fd, LOCK_UN);
    ::close(lock_fd);
    return ok;
#endif
}

static bool file_lock_writer_child(const fs::path& journal, int writer, int events, bool binary) {
    const fs::path lock_path = journal.string() + ".lock";
    for (int first = 0; first < events; first += 25) {
        std::vector<unsigned char> payload;
        for (int i = first; i < std::min(first + 25, events); ++i) {
            const std::uint64_t sequence = static_cast<std::uint64_t>(writer * events + i + 1);
            if (binary) {
                const auto frame = encode(make_event(sequence));
                payload.insert(payload.end(), frame.begin(), frame.end());
            } else {
                const auto line = json_event(make_event(sequence));
                payload.insert(payload.end(), line.begin(), line.end());
            }
        }
        if (!append_locked_batch(journal, lock_path, payload)) return false;
    }
    return true;
}

static bool launch_file_writer(const std::string& executable, const fs::path& journal,
        int writer, int events, bool binary) {
#ifdef _WIN32
    auto quote_arg = [](const std::wstring& value) {
        std::wstring q = L"\""; std::size_t slashes = 0;
        for (wchar_t ch : value) {
            if (ch == L'\\') { ++slashes; continue; }
            if (ch == L'"') { q.append(slashes * 2 + 1, L'\\'); q.push_back(L'"'); }
            else { q.append(slashes, L'\\'); q.push_back(ch); }
            slashes = 0;
        }
        q.append(slashes * 2, L'\\'); q.push_back(L'"'); return q;
    };
    const std::wstring exe = fs::absolute(fs::path(executable)).wstring();
    const std::wstring path = fs::absolute(journal).wstring();
    std::wstring command = quote_arg(exe) + L" --file-writer-child " +
        quote_arg(path) + L" " + std::to_wstring(writer) + L" " +
        std::to_wstring(events) + (binary ? L" binary" : L" jsonl");
    STARTUPINFOW startup{}; startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, FALSE,
            CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process)) return false;
    const DWORD wait = WaitForSingleObject(process.hProcess, 30000);
    DWORD code = STILL_ACTIVE;
    const bool ok = wait == WAIT_OBJECT_0 && GetExitCodeProcess(process.hProcess, &code) && code == 0;
    CloseHandle(process.hThread); CloseHandle(process.hProcess);
    return ok;
#else
    std::ostringstream cmd;
    cmd << "\"" << executable << "\" --file-writer-child \"" << journal.string()
        << "\" " << writer << " " << events << (binary ? " binary" : " jsonl");
    return std::system(cmd.str().c_str()) == 0;
#endif
}


static bool validate_locked_file(const fs::path& journal, int expected, bool binary, bool& complete);

static bool hold_file_lock_child(const fs::path& lock_path, const fs::path& ready_path) {
#ifdef _WIN32
    HANDLE lock_handle = CreateFileW(lock_path.c_str(), GENERIC_READ | GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (lock_handle == INVALID_HANDLE_VALUE) return false;
    OVERLAPPED ov{};
    if (!LockFileEx(lock_handle, LOCKFILE_EXCLUSIVE_LOCK, 0, 1, 0, &ov)) {
        CloseHandle(lock_handle); return false;
    }
    { std::ofstream ready(ready_path, std::ios::binary); ready << "locked\n"; ready.flush(); }
    Sleep(INFINITE);
    UnlockFileEx(lock_handle, 0, 1, 0, &ov);
    CloseHandle(lock_handle);
    return true;
#else
    const int fd = ::open(lock_path.c_str(), O_CREAT | O_RDWR, 0600);
    if (fd < 0 || ::flock(fd, LOCK_EX) != 0) { if (fd >= 0) ::close(fd); return false; }
    { std::ofstream ready(ready_path, std::ios::binary); ready << "locked\n"; ready.flush(); }
    for (;;) ::pause();
    ::flock(fd, LOCK_UN);
    ::close(fd);
    return true;
#endif
}

static bool lock_acquisition_times_out(const fs::path& lock_path) {
    constexpr std::uint64_t timeout_ms = 250;
#ifdef _WIN32
    HANDLE h = CreateFileW(lock_path.c_str(), GENERIC_READ | GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    OVERLAPPED ov{};
    const ULONGLONG start = GetTickCount64();
    const ULONGLONG deadline = start + timeout_ms;
    bool acquired = false;
    do {
        if (LockFileEx(h, LOCKFILE_EXCLUSIVE_LOCK | LOCKFILE_FAIL_IMMEDIATELY, 0, 1, 0, &ov)) {
            acquired = true; break;
        }
        if (GetLastError() != ERROR_LOCK_VIOLATION) break;
        Sleep(10);
    } while (GetTickCount64() < deadline);
    const ULONGLONG elapsed = GetTickCount64() - start;
    if (acquired) UnlockFileEx(h, 0, 1, 0, &ov);
    CloseHandle(h);
    return !acquired && elapsed >= 200 && elapsed <= 1500;
#else
    const int fd = ::open(lock_path.c_str(), O_CREAT | O_RDWR, 0600);
    if (fd < 0) return false;
    const auto start = Clock::now();
    const auto deadline = start + std::chrono::milliseconds(timeout_ms);
    bool acquired = false;
    do {
        if (::flock(fd, LOCK_EX | LOCK_NB) == 0) { acquired = true; break; }
        if (errno != EWOULDBLOCK && errno != EAGAIN && errno != EINTR) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    } while (Clock::now() < deadline);
    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start).count();
    if (acquired) ::flock(fd, LOCK_UN);
    ::close(fd);
    return !acquired && elapsed >= 200 && elapsed <= 1500;
#endif
}

static bool terminate_lock_holder(const std::string& executable,
        const fs::path& lock_path, const fs::path& ready_path) {
    fs::remove(ready_path);
#ifdef _WIN32
    auto quote_arg = [](const std::wstring& value) {
        std::wstring q = L"\""; std::size_t slashes = 0;
        for (wchar_t ch : value) {
            if (ch == L'\\') { ++slashes; continue; }
            if (ch == L'"') { q.append(slashes * 2 + 1, L'\\'); q.push_back(L'"'); }
            else { q.append(slashes, L'\\'); q.push_back(ch); }
            slashes = 0;
        }
        q.append(slashes * 2, L'\\'); q.push_back(L'"'); return q;
    };
    const std::wstring exe = fs::absolute(fs::path(executable)).wstring();
    const std::wstring lock = fs::absolute(lock_path).wstring();
    const std::wstring ready = fs::absolute(ready_path).wstring();
    std::wstring command = quote_arg(exe) + L" --hold-lock-child " +
        quote_arg(lock) + L" " + quote_arg(ready);
    STARTUPINFOW startup{}; startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, FALSE,
            CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process)) return false;
    const auto deadline = Clock::now() + std::chrono::seconds(10);
    while (!fs::exists(ready_path) && Clock::now() < deadline)
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    const bool acquired = fs::exists(ready_path);
    const bool timeout_ok = acquired && lock_acquisition_times_out(lock_path);
    const bool killed = acquired && TerminateProcess(process.hProcess, 77) != 0;
    const DWORD wait = WaitForSingleObject(process.hProcess, 10000);
    DWORD code = STILL_ACTIVE;
    const bool exited = wait == WAIT_OBJECT_0 && GetExitCodeProcess(process.hProcess, &code) && code == 77;
    CloseHandle(process.hThread); CloseHandle(process.hProcess);
    return acquired && timeout_ok && killed && exited;
#else
    const pid_t pid = ::fork();
    if (pid < 0) return false;
    if (pid == 0) {
        const std::string exe = fs::absolute(fs::path(executable)).string();
        const std::string lock = fs::absolute(lock_path).string();
        const std::string ready = fs::absolute(ready_path).string();
        ::execl(exe.c_str(), exe.c_str(), "--hold-lock-child", lock.c_str(), ready.c_str(), (char*)nullptr);
        _exit(127);
    }
    const auto deadline = Clock::now() + std::chrono::seconds(10);
    while (!fs::exists(ready_path) && Clock::now() < deadline)
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    const bool acquired = fs::exists(ready_path);
    const bool timeout_ok = acquired && lock_acquisition_times_out(lock_path);
    const bool killed = acquired && ::kill(pid, SIGKILL) == 0;
    int status = 0;
    const bool waited = ::waitpid(pid, &status, 0) == pid;
    return acquired && timeout_ok && killed && waited && WIFSIGNALED(status) && WTERMSIG(status) == SIGKILL;
#endif
}

static bool forced_lock_release_test(const fs::path& root, const std::string& executable,
        bool binary) {
    const fs::path journal = root / (binary ? "forced-kill.bin" : "forced-kill.jsonl");
    const fs::path lock_path = journal.string() + ".lock";
    const fs::path ready_path = root / (binary ? "forced-kill-bin.ready" : "forced-kill-jsonl.ready");
    fs::remove(journal); fs::remove(lock_path); fs::remove(ready_path);
    if (!terminate_lock_holder(executable, lock_path, ready_path)) return false;
    if (!launch_file_writer(executable, journal, 0, 1, binary)) return false;
    bool complete = false;
    return validate_locked_file(journal, 1, binary, complete) && complete;
}

static bool validate_locked_file(const fs::path& journal, int expected,
        bool binary, bool& complete) {
    std::vector<std::uint64_t> sequences;
    bool malformed = false;
    if (binary) {
        std::ifstream in(journal, std::ios::binary);
        std::vector<unsigned char> frame(52);
        while (in.peek() != EOF) {
            in.read(reinterpret_cast<char*>(frame.data()), 52);
            if (in.gcount() != 52 || std::string(frame.begin(), frame.begin()+4) != "DGE1" ||
                get_u32(frame.data()+48) != crc32(frame.data(),48)) { malformed=true; break; }
            sequences.push_back(get_u64(frame.data()+8));
        }
    } else {
        std::ifstream in(journal, std::ios::binary);
        std::string line;
        while (std::getline(in,line)) {
            const std::string key="\"sequence\":";
            const auto pos=line.find(key);
            if (pos==std::string::npos || line.empty()) { malformed=true; break; }
            const auto begin=pos+key.size(), end=line.find(',',begin);
            if (end==std::string::npos) { malformed=true; break; }
            try { sequences.push_back(std::stoull(line.substr(begin,end-begin))); }
            catch (...) { malformed=true; break; }
        }
        if (in.bad()) malformed=true;
        // A final JSONL record is valid only when terminated by a newline.
        if (!malformed) {
            std::ifstream tail(journal, std::ios::binary);
            tail.seekg(0, std::ios::end);
            const auto size = tail.tellg();
            if (size > 0) {
                tail.seekg(-1, std::ios::end);
                char last = 0;
                tail.get(last);
                if (!tail || last != '\n') malformed = true;
            }
        }
    }
    std::sort(sequences.begin(),sequences.end());
    complete = !malformed && sequences.size()==static_cast<std::size_t>(expected);
    if (complete) for (int i=0;i<expected;++i)
        if (sequences[static_cast<std::size_t>(i)] != static_cast<std::uint64_t>(i+1)) {
            complete=false; break;
        }
    return complete;
}

static bool file_lock_multiprocess_test(const fs::path& root,
        const std::string& executable, bool binary, bool& recovery_ok,
        bool& incomplete_tail_detected) {
    incomplete_tail_detected = false;
    constexpr int writers=4, per_writer=250;
    const fs::path journal=root/(binary?"multiprocess-locked.bin":"multiprocess-locked.jsonl");
    const fs::path lock_path=journal.string()+".lock";
    fs::remove(journal); fs::remove(lock_path);
    std::atomic<bool> ok{true};
    std::vector<std::thread> launchers;
    for(int w=0;w<writers;++w)
        launchers.emplace_back([&,w]{
            if(!launch_file_writer(executable,journal,w,per_writer,binary)) ok.store(false);
        });
    for(auto& t:launchers)t.join();
    if(!ok.load()) return false;
    if (!validate_locked_file(journal,writers*per_writer,binary,recovery_ok)) return false;
    if (binary) return true;

    // Remove the final newline to simulate a torn final JSONL record.
    const fs::path incomplete = root / "multiprocess-locked-incomplete.jsonl";
    fs::copy_file(journal, incomplete, fs::copy_options::overwrite_existing);
    const auto size = fs::file_size(incomplete);
    if (size == 0) return false;
    fs::resize_file(incomplete, size - 1);
    bool incomplete_is_complete = true;
    validate_locked_file(incomplete, writers*per_writer, false, incomplete_is_complete);
    incomplete_tail_detected = !incomplete_is_complete;
    return incomplete_tail_detected;
}

static bool sqlite_process_writer_child(const fs::path& path, int writer, int events) {
    sqlite3* db = nullptr;
    if (sqlite3_open(path.string().c_str(), &db) != SQLITE_OK) {
        if (db) sqlite3_close(db);
        return false;
    }
    sqlite3_busy_timeout(db, 15000);
    if (sqlite3_exec(db, "PRAGMA synchronous=FULL", nullptr, nullptr, nullptr) != SQLITE_OK) {
        sqlite3_close(db); return false;
    }
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, "INSERT INTO events(sequence,writer_id) VALUES(?,?)",
                           -1, &stmt, nullptr) != SQLITE_OK) {
        sqlite3_close(db); return false;
    }
    bool ok = true;
    for (int first = 0; first < events; first += 25) {
        if (sqlite3_exec(db, "BEGIN IMMEDIATE", nullptr, nullptr, nullptr) != SQLITE_OK) {
            ok = false; break;
        }
        for (int i = first; i < std::min(first + 25, events); ++i) {
            const sqlite3_int64 sequence = static_cast<sqlite3_int64>(writer * events + i + 1);
            sqlite3_bind_int64(stmt, 1, sequence);
            sqlite3_bind_int(stmt, 2, writer);
            const int rc = sqlite3_step(stmt);
            sqlite3_reset(stmt);
            sqlite3_clear_bindings(stmt);
            if (rc != SQLITE_DONE) { ok = false; break; }
        }
        if (!ok || sqlite3_exec(db, "COMMIT", nullptr, nullptr, nullptr) != SQLITE_OK) {
            sqlite3_exec(db, "ROLLBACK", nullptr, nullptr, nullptr);
            ok = false; break;
        }
    }
    sqlite3_finalize(stmt);
    sqlite3_close(db);
    return ok;
}

static bool sqlite_multiprocess_writer_test(const fs::path& path,
        const std::string& executable) {
    constexpr int writers = 4;
    constexpr int events_per_writer = 250;
    sqlite3* setup_db = nullptr;
    if (sqlite3_open(path.string().c_str(), &setup_db) != SQLITE_OK) {
        if (setup_db) sqlite3_close(setup_db);
        return false;
    }
    char* err = nullptr;
    const char* setup = "PRAGMA journal_mode=WAL; PRAGMA synchronous=FULL;"
                        "CREATE TABLE events(sequence INTEGER PRIMARY KEY, writer_id INTEGER NOT NULL);";
    if (sqlite3_exec(setup_db, setup, nullptr, nullptr, &err) != SQLITE_OK) {
        sqlite3_free(err); sqlite3_close(setup_db); return false;
    }
    sqlite3_close(setup_db);

    std::atomic<bool> children_ok{true};
    std::vector<std::thread> launchers;
    for (int writer = 0; writer < writers; ++writer) {
        launchers.emplace_back([&, writer]() {
            bool child_ok = false;
#ifdef _WIN32
            auto quote_windows_arg = [](const std::wstring& value) {
                std::wstring quoted = L"\"";
                std::size_t slashes = 0;
                for (wchar_t ch : value) {
                    if (ch == L'\\') { ++slashes; continue; }
                    if (ch == L'\"') {
                        quoted.append(slashes * 2 + 1, L'\\');
                        quoted.push_back(L'\"');
                    } else {
                        quoted.append(slashes, L'\\');
                        quoted.push_back(ch);
                    }
                    slashes = 0;
                }
                quoted.append(slashes * 2, L'\\');
                quoted.push_back(L'\"');
                return quoted;
            };
            const std::wstring exe = fs::absolute(fs::path(executable)).wstring();
            const std::wstring db_path = fs::absolute(path).wstring();
            std::wstring command = quote_windows_arg(exe) +
                L" --sqlite-writer-child " + quote_windows_arg(db_path) +
                L" " + std::to_wstring(writer) + L" " +
                std::to_wstring(events_per_writer);
            STARTUPINFOW startup{};
            startup.cb = sizeof(startup);
            PROCESS_INFORMATION process{};
            if (CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, FALSE,
                    CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process)) {
                const DWORD wait_result = WaitForSingleObject(process.hProcess, 30000);
                DWORD exit_code = STILL_ACTIVE;
                const bool got_exit = wait_result == WAIT_OBJECT_0 &&
                    GetExitCodeProcess(process.hProcess, &exit_code);
                child_ok = got_exit && exit_code == 0;
                CloseHandle(process.hThread);
                CloseHandle(process.hProcess);
            }
#else
            std::ostringstream command;
            command << "\"" << executable << "\" --sqlite-writer-child \""
                    << path.string() << "\" " << writer << " " << events_per_writer;
            child_ok = std::system(command.str().c_str()) == 0;
#endif
            if (!child_ok) children_ok.store(false);
        });
    }
    for (auto& launcher : launchers) launcher.join();
    if (!children_ok.load()) return false;

    sqlite3* verify = nullptr;
    if (sqlite3_open_v2(path.string().c_str(), &verify, SQLITE_OPEN_READONLY, nullptr) != SQLITE_OK) {
        if (verify) sqlite3_close(verify);
        return false;
    }
    sqlite3_stmt* stmt = nullptr;
    bool counts_ok = false;
    if (sqlite3_prepare_v2(verify,
            "SELECT COUNT(*), COUNT(DISTINCT sequence) FROM events", -1, &stmt, nullptr) == SQLITE_OK &&
        sqlite3_step(stmt) == SQLITE_ROW) {
        counts_ok = sqlite3_column_int(stmt, 0) == writers * events_per_writer &&
                    sqlite3_column_int(stmt, 1) == writers * events_per_writer;
    }
    if (stmt) sqlite3_finalize(stmt);
    sqlite3_close(verify);
    return counts_ok && sqlite_integrity_check(path);
}

static bool sqlite_concurrent_writer_test(const fs::path& path, bool& concurrent_reader_ok);

static bool run_sqlite_self_tests(const fs::path& root, const fs::path& database,
        bool& integrity_ok, bool& corruption_detected, bool& uncommitted_rollback_ok,
        bool& concurrent_writers_ok, bool& concurrent_reader_ok,
        bool& concurrent_processes_ok, const std::string& executable) {
    integrity_ok = sqlite_integrity_check(database);

    const fs::path corrupted = root / "events-corrupted.sqlite3";
    fs::copy_file(database, corrupted, fs::copy_options::overwrite_existing);
    const auto original_size = fs::file_size(corrupted);
    if (original_size < 4096) return false;
    fs::resize_file(corrupted, original_size / 2);
    corruption_detected = !sqlite_integrity_check(corrupted);

    const fs::path interrupted = root / "transaction-interrupted.sqlite3";
    sqlite3* db = nullptr;
    if (sqlite3_open(interrupted.string().c_str(), &db) != SQLITE_OK) {
        if (db) sqlite3_close(db);
        return false;
    }
    char* err = nullptr;
    const char* setup = "CREATE TABLE sample(value INTEGER NOT NULL);"
                        "BEGIN IMMEDIATE; INSERT INTO sample(value) VALUES(42);";
    if (sqlite3_exec(db, setup, nullptr, nullptr, &err) != SQLITE_OK) {
        sqlite3_free(err); sqlite3_close(db); return false;
    }
    // Closing with an uncommitted transaction exercises SQLite's rollback-on-close behavior.
    const int close_rc = sqlite3_close(db);
    if (close_rc != SQLITE_OK) return false;

    if (sqlite3_open(interrupted.string().c_str(), &db) != SQLITE_OK) {
        if (db) sqlite3_close(db);
        return false;
    }
    sqlite3_stmt* query = nullptr;
    if (sqlite3_prepare_v2(db, "SELECT COUNT(*) FROM sample", -1, &query, nullptr) != SQLITE_OK) {
        sqlite3_close(db); return false;
    }
    const bool row_ok = sqlite3_step(query) == SQLITE_ROW &&
                        sqlite3_column_int64(query, 0) == 0;
    sqlite3_finalize(query);
    const bool integrity_after_reopen = sqlite_integrity_check(interrupted);
    sqlite3_close(db);
    uncommitted_rollback_ok = row_ok && integrity_after_reopen;
    concurrent_writers_ok = sqlite_concurrent_writer_test(root / "concurrent-writers.sqlite3", concurrent_reader_ok);
    concurrent_processes_ok = sqlite_multiprocess_writer_test(root / "multiprocess-writers.sqlite3", executable);
    return integrity_ok && corruption_detected && uncommitted_rollback_ok && concurrent_writers_ok && concurrent_reader_ok && concurrent_processes_ok;
}


static bool sqlite_concurrent_writer_test(const fs::path& path, bool& concurrent_reader_ok) {
    constexpr int writers = 4;
    constexpr int events_per_writer = 250;
    sqlite3* setup_db = nullptr;
    if (sqlite3_open(path.string().c_str(), &setup_db) != SQLITE_OK) {
        if (setup_db) sqlite3_close(setup_db);
        return false;
    }
    char* err = nullptr;
    const char* setup = "PRAGMA journal_mode=WAL; PRAGMA synchronous=FULL;"
                        "CREATE TABLE events(sequence INTEGER PRIMARY KEY, writer_id INTEGER NOT NULL);";
    if (sqlite3_exec(setup_db, setup, nullptr, nullptr, &err) != SQLITE_OK) {
        sqlite3_free(err); sqlite3_close(setup_db); return false;
    }
    sqlite3_close(setup_db);

    std::atomic<bool> ok{true};
    std::atomic<bool> writers_finished{false};
    std::atomic<bool> reader_ok{true};
    std::atomic<bool> reader_ready{false};
    std::atomic<bool> reader_observed_intermediate{false};
    std::thread reader([&]() {
        sqlite3* db = nullptr;
        if (sqlite3_open_v2(path.string().c_str(), &db, SQLITE_OPEN_READONLY, nullptr) != SQLITE_OK) {
            if (db) sqlite3_close(db);
            reader_ok.store(false); return;
        }
        sqlite3_busy_timeout(db, 10000);
        sqlite3_stmt* query = nullptr;
        if (sqlite3_prepare_v2(db, "SELECT COUNT(*) FROM events", -1, &query, nullptr) != SQLITE_OK) {
            sqlite3_close(db); reader_ok.store(false); return;
        }
        sqlite3_int64 previous = 0;
        reader_ready.store(true);
        do {
            const int rc = sqlite3_step(query);
            if (rc != SQLITE_ROW) { reader_ok.store(false); break; }
            const sqlite3_int64 current = sqlite3_column_int64(query, 0);
            if (current < previous) { reader_ok.store(false); break; }
            if (current > 0 && current < writers * events_per_writer)
                reader_observed_intermediate.store(true);
            previous = current;
            sqlite3_reset(query);
            if (!writers_finished.load()) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        } while (!writers_finished.load());
        sqlite3_finalize(query);
        sqlite3_close(db);
    });
    while (!reader_ready.load()) std::this_thread::yield();
    std::vector<std::thread> workers;
    for (int writer = 0; writer < writers; ++writer) {
        workers.emplace_back([&, writer]() {
            sqlite3* db = nullptr;
            if (sqlite3_open(path.string().c_str(), &db) != SQLITE_OK) {
                if (db) sqlite3_close(db);
                ok.store(false); return;
            }
            sqlite3_busy_timeout(db, 10000);
            sqlite3_exec(db, "PRAGMA synchronous=FULL", nullptr, nullptr, nullptr);
            sqlite3_stmt* stmt = nullptr;
            if (sqlite3_prepare_v2(db, "INSERT INTO events(sequence,writer_id) VALUES(?,?)",
                                   -1, &stmt, nullptr) != SQLITE_OK) {
                sqlite3_close(db); ok.store(false); return;
            }
            for (int first = 0; first < events_per_writer; first += 25) {
                if (sqlite3_exec(db, "BEGIN IMMEDIATE", nullptr, nullptr, nullptr) != SQLITE_OK) {
                    ok.store(false); break;
                }
                bool batch_ok = true;
                for (int i = first; i < std::min(first + 25, events_per_writer); ++i) {
                    const sqlite3_int64 sequence =
                        static_cast<sqlite3_int64>(writer * events_per_writer + i + 1);
                    sqlite3_bind_int64(stmt, 1, sequence);
                    sqlite3_bind_int(stmt, 2, writer);
                    if (sqlite3_step(stmt) != SQLITE_DONE) batch_ok = false;
                    sqlite3_reset(stmt);
                    sqlite3_clear_bindings(stmt);
                    if (!batch_ok) break;
                }
                if (!batch_ok || sqlite3_exec(db, "COMMIT", nullptr, nullptr, nullptr) != SQLITE_OK) {
                    sqlite3_exec(db, "ROLLBACK", nullptr, nullptr, nullptr);
                    ok.store(false); break;
                }
            }
            sqlite3_finalize(stmt);
            sqlite3_close(db);
        });
    }
    for (auto& worker : workers) worker.join();
    writers_finished.store(true);
    reader.join();
    concurrent_reader_ok = reader_ok.load() && reader_observed_intermediate.load();
    if (!ok.load() || !concurrent_reader_ok) return false;

    sqlite3* verify = nullptr;
    if (sqlite3_open_v2(path.string().c_str(), &verify, SQLITE_OPEN_READONLY, nullptr) != SQLITE_OK) {
        if (verify) sqlite3_close(verify);
        return false;
    }
    sqlite3_stmt* stmt = nullptr;
    bool counts_ok = false;
    if (sqlite3_prepare_v2(verify,
            "SELECT COUNT(*), COUNT(DISTINCT sequence) FROM events", -1, &stmt, nullptr) == SQLITE_OK &&
        sqlite3_step(stmt) == SQLITE_ROW) {
        counts_ok = sqlite3_column_int(stmt, 0) == writers * events_per_writer &&
                    sqlite3_column_int(stmt, 1) == writers * events_per_writer;
    }
    if (stmt) sqlite3_finalize(stmt);
    sqlite3_close(verify);
    return counts_ok && sqlite_integrity_check(path);
}

static bool run_recovery_self_tests(const fs::path& root, std::uint64_t count,
                                    bool& truncation_ok, bool& crc_ok, bool& jsonl_tail_ok) {
    std::uint64_t recovered = 0; bool damaged = false;
    const fs::path truncated = root / "events-truncated.bin";
    fs::copy_file(root / "events.bin", truncated, fs::copy_options::overwrite_existing);
    { std::ofstream out(truncated, std::ios::binary | std::ios::app); out.put('X'); }
    recover_binary(truncated, recovered, damaged);
    truncation_ok = damaged && recovered == count;

    const fs::path corrupted = root / "events-corrupted.bin";
    fs::copy_file(root / "events.bin", corrupted, fs::copy_options::overwrite_existing);
    {
        std::fstream file(corrupted, std::ios::binary | std::ios::in | std::ios::out);
        file.seekg(20);
        char byte = 0; file.read(&byte, 1);
        if (!file) return false;
        byte ^= 0x01;
        file.seekp(20); file.write(&byte, 1); file.flush();
        if (!file) return false;
    }
    recover_binary(corrupted, recovered, damaged);
    crc_ok = damaged && recovered < count;

    const fs::path tail = root / "events-jsonl-tail.jsonl";
    fs::copy_file(root / "events.jsonl", tail, fs::copy_options::overwrite_existing);
    { std::ofstream out(tail, std::ios::binary | std::ios::app); out << "{\"sequence\":" << (count + 1) << ",\"partial\":"; }
    recover_jsonl(tail, recovered, damaged);
    jsonl_tail_ok = damaged && recovered == count;
    return truncation_ok && crc_ok && jsonl_tail_ok;
}

 
static bool exhaustive_truncation_self_tests(const fs::path& root,
        std::uint64_t& binary_positions_tested, std::uint64_t& jsonl_positions_tested,
        bool& binary_all_positions_ok, bool& jsonl_all_positions_ok) {
    const auto first_frame = encode(make_event(1));
    const auto second_frame = encode(make_event(2));
    const fs::path binary_path = root / "exhaustive-truncation.bin";
    binary_positions_tested = 0; binary_all_positions_ok = true;
    for (std::size_t prefix = 0; prefix < second_frame.size(); ++prefix) {
        {
            std::ofstream out(binary_path, std::ios::binary | std::ios::trunc);
            if (!out) return false;
            out.write(reinterpret_cast<const char*>(first_frame.data()), static_cast<std::streamsize>(first_frame.size()));
            if (prefix) out.write(reinterpret_cast<const char*>(second_frame.data()), static_cast<std::streamsize>(prefix));
            out.flush(); if (!out) return false;
        }
        std::uint64_t recovered = 0; bool damaged = false;
        if (!recover_binary(binary_path, recovered, damaged)) return false;
        if (recovered != 1 || damaged != (prefix != 0)) binary_all_positions_ok = false;
        ++binary_positions_tested;
    }
    const std::string first_line = json_event(make_event(1));
    const std::string second_line = json_event(make_event(2));
    const fs::path jsonl_path = root / "exhaustive-truncation.jsonl";
    jsonl_positions_tested = 0; jsonl_all_positions_ok = true;
    for (std::size_t prefix = 0; prefix < second_line.size(); ++prefix) {
        {
            std::ofstream out(jsonl_path, std::ios::binary | std::ios::trunc);
            if (!out) return false;
            out.write(first_line.data(), static_cast<std::streamsize>(first_line.size()));
            if (prefix) out.write(second_line.data(), static_cast<std::streamsize>(prefix));
            out.flush(); if (!out) return false;
        }
        std::uint64_t recovered = 0; bool damaged = false;
        if (!recover_jsonl(jsonl_path, recovered, damaged)) return false;
        if (recovered != 1 || damaged != (prefix != 0)) jsonl_all_positions_ok = false;
        ++jsonl_positions_tested;
    }
    return binary_all_positions_ok && jsonl_all_positions_ok;
}



static bool segment_rotation_self_tests(const fs::path& root,
        bool& binary_quarantine_ok, bool& binary_resume_ok,
        bool& jsonl_quarantine_ok, bool& jsonl_resume_ok) {
    const auto b1 = encode(make_event(1));
    const auto b2 = encode(make_event(2));
    const fs::path bp = root / "rotation-binary.active";
    const fs::path bq = root / "rotation-binary.quarantine";
    const fs::path bn = root / "rotation-binary-next.active";
    {
        std::ofstream out(bp, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out.write(reinterpret_cast<const char*>(b1.data()), static_cast<std::streamsize>(b1.size()));
        out.write(reinterpret_cast<const char*>(b2.data()), 17);
        out.flush();
        if (!out) return false;
    }
    std::string before;
    {
        std::ifstream bi(bp, std::ios::binary);
        if (!bi) return false;
        before.assign(std::istreambuf_iterator<char>(bi), std::istreambuf_iterator<char>());
    }
    std::uint64_t count = 0; bool damaged = false;
    if (!recover_binary(bp, count, damaged) || count != 1 || !damaged) return false;
    std::error_code ec;
    fs::rename(bp, bq, ec);
    if (ec || fs::exists(bp) || !fs::exists(bq)) return false;
    std::string quarantined;
    {
        std::ifstream bqi(bq, std::ios::binary);
        if (!bqi) return false;
        quarantined.assign(std::istreambuf_iterator<char>(bqi), std::istreambuf_iterator<char>());
    }
    binary_quarantine_ok = before == quarantined;
    {
        std::ofstream out(bn, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out.write(reinterpret_cast<const char*>(b2.data()), static_cast<std::streamsize>(b2.size()));
        out.flush();
        if (!out || !durable_sync(bn)) return false;
    }
    count = 0; damaged = true;
    binary_resume_ok = recover_binary(bn, count, damaged, 2) && count == 1 && !damaged;

    const std::string j1 = json_event(make_event(1));
    const std::string j2 = json_event(make_event(2));
    const fs::path jp = root / "rotation-jsonl.active";
    const fs::path jq = root / "rotation-jsonl.quarantine";
    const fs::path jn = root / "rotation-jsonl-next.active";
    {
        std::ofstream out(jp, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out.write(j1.data(), static_cast<std::streamsize>(j1.size()));
        out.write(j2.data(), 19);
        out.flush();
        if (!out) return false;
    }
    std::string jbefore;
    {
        std::ifstream ji(jp, std::ios::binary);
        if (!ji) return false;
        jbefore.assign(std::istreambuf_iterator<char>(ji), std::istreambuf_iterator<char>());
    }
    count = 0; damaged = false;
    if (!recover_jsonl(jp, count, damaged) || count != 1 || !damaged) return false;
    fs::rename(jp, jq, ec);
    if (ec || fs::exists(jp) || !fs::exists(jq)) return false;
    std::string jquarantined;
    {
        std::ifstream jqi(jq, std::ios::binary);
        if (!jqi) return false;
        jquarantined.assign(std::istreambuf_iterator<char>(jqi), std::istreambuf_iterator<char>());
    }
    jsonl_quarantine_ok = jbefore == jquarantined;
    {
        std::ofstream out(jn, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out.write(j2.data(), static_cast<std::streamsize>(j2.size()));
        out.flush();
        if (!out || !durable_sync(jn)) return false;
    }
    count = 0; damaged = true;
    jsonl_resume_ok = recover_jsonl(jn, count, damaged, 2) && count == 1 && !damaged;
    return binary_quarantine_ok && binary_resume_ok && jsonl_quarantine_ok && jsonl_resume_ok;
}



static bool resume_binary_rotation(const fs::path& active, const fs::path& quarantine,
        const fs::path& next, const std::vector<unsigned char>& next_frame,
        std::uint64_t next_sequence, bool stop_after_quarantine) {
    std::error_code ec;
    if (fs::exists(active)) {
        if (fs::exists(quarantine)) return false; // Never overwrite preserved evidence.
        std::uint64_t recovered = 0; bool damaged = false;
        if (!recover_binary(active, recovered, damaged) || !damaged) return false;
        fs::rename(active, quarantine, ec);
        if (ec) return false;
    } else if (!fs::exists(quarantine)) {
        return false;
    }
    if (stop_after_quarantine) return true; // Simulated process interruption.
    if (!fs::exists(next)) {
        std::ofstream out(next, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out.write(reinterpret_cast<const char*>(next_frame.data()),
                  static_cast<std::streamsize>(next_frame.size()));
        out.flush();
        if (!out || !durable_sync(next)) return false;
    }
    std::uint64_t count = 0; bool damaged = false;
    return recover_binary(next, count, damaged, next_sequence) &&
           count == 1 && !damaged;
}

static bool resume_jsonl_rotation(const fs::path& active, const fs::path& quarantine,
        const fs::path& next, const std::string& next_line,
        std::uint64_t next_sequence, bool stop_after_quarantine) {
    std::error_code ec;
    if (fs::exists(active)) {
        if (fs::exists(quarantine)) return false;
        std::uint64_t recovered = 0; bool damaged = false;
        if (!recover_jsonl(active, recovered, damaged) || !damaged) return false;
        fs::rename(active, quarantine, ec);
        if (ec) return false;
    } else if (!fs::exists(quarantine)) {
        return false;
    }
    if (stop_after_quarantine) return true;
    if (!fs::exists(next)) {
        std::ofstream out(next, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out.write(next_line.data(), static_cast<std::streamsize>(next_line.size()));
        out.flush();
        if (!out || !durable_sync(next)) return false;
    }
    std::uint64_t count = 0; bool damaged = false;
    return recover_jsonl(next, count, damaged, next_sequence) &&
           count == 1 && !damaged;
}

static bool rotation_idempotence_self_tests(const fs::path& root,
        bool& binary_restart_idempotent, bool& jsonl_restart_idempotent) {
    const auto b1 = encode(make_event(1));
    const auto b2 = encode(make_event(2));
    const fs::path ba = root / "restart-binary.active";
    const fs::path bq = root / "restart-binary.quarantine";
    const fs::path bn = root / "restart-binary-next.active";
    {
        std::ofstream out(ba, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out.write(reinterpret_cast<const char*>(b1.data()), static_cast<std::streamsize>(b1.size()));
        out.write(reinterpret_cast<const char*>(b2.data()), 13);
        out.flush();
        if (!out) return false;
    }
    if (!resume_binary_rotation(ba, bq, bn, b2, 2, true)) return false;
    if (fs::exists(ba) || !fs::exists(bq) || fs::exists(bn)) return false;
    if (!resume_binary_rotation(ba, bq, bn, b2, 2, false)) return false;
    const auto qsize = fs::file_size(bq);
    if (!resume_binary_rotation(ba, bq, bn, b2, 2, false)) return false;
    binary_restart_idempotent = !fs::exists(ba) && fs::file_size(bq) == qsize &&
        fs::exists(bn);

    const std::string j1 = json_event(make_event(1));
    const std::string j2 = json_event(make_event(2));
    const fs::path ja = root / "restart-jsonl.active";
    const fs::path jq = root / "restart-jsonl.quarantine";
    const fs::path jn = root / "restart-jsonl-next.active";
    {
        std::ofstream out(ja, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out.write(j1.data(), static_cast<std::streamsize>(j1.size()));
        out.write(j2.data(), 15);
        out.flush();
        if (!out) return false;
    }
    if (!resume_jsonl_rotation(ja, jq, jn, j2, 2, true)) return false;
    if (fs::exists(ja) || !fs::exists(jq) || fs::exists(jn)) return false;
    if (!resume_jsonl_rotation(ja, jq, jn, j2, 2, false)) return false;
    const auto jqsize = fs::file_size(jq);
    if (!resume_jsonl_rotation(ja, jq, jn, j2, 2, false)) return false;
    jsonl_restart_idempotent = !fs::exists(ja) && fs::file_size(jq) == jqsize &&
        fs::exists(jn);
    return binary_restart_idempotent && jsonl_restart_idempotent;
}



static bool rotation_failure_self_tests(const fs::path& root,
        bool& binary_collision_safe, bool& jsonl_collision_safe,
        bool& binary_creation_failure_safe, bool& jsonl_creation_failure_safe) {
    auto read_bytes = [](const fs::path& path, std::string& value) {
        std::ifstream in(path, std::ios::binary);
        if (!in) return false;
        value.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        return true;
    };

    const auto b1 = encode(make_event(1));
    const auto b2 = encode(make_event(2));
    const std::string binary_sentinel = "existing-quarantine-must-not-be-overwritten";
    const fs::path ba = root / "collision-binary.active";
    const fs::path bq = root / "collision-binary.quarantine";
    const fs::path bn = root / "collision-binary-next.active";
    {
        std::ofstream out(ba, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out.write(reinterpret_cast<const char*>(b1.data()), static_cast<std::streamsize>(b1.size()));
        out.write(reinterpret_cast<const char*>(b2.data()), 11);
        out.flush();
        if (!out) return false;
    }
    std::string binary_original;
    if (!read_bytes(ba, binary_original)) return false;
    { std::ofstream out(bq, std::ios::binary | std::ios::trunc); out << binary_sentinel; }
    if (resume_binary_rotation(ba, bq, bn, b2, 2, false)) return false;
    std::string binary_after, binary_quarantine_after;
    binary_collision_safe = read_bytes(ba, binary_after) &&
        read_bytes(bq, binary_quarantine_after) &&
        binary_after == binary_original &&
        binary_quarantine_after == binary_sentinel && !fs::exists(bn);

    const std::string j1 = json_event(make_event(1));
    const std::string j2 = json_event(make_event(2));
    const std::string jsonl_sentinel = "existing-jsonl-quarantine-must-not-be-overwritten";
    const fs::path ja = root / "collision-jsonl.active";
    const fs::path jq = root / "collision-jsonl.quarantine";
    const fs::path jn = root / "collision-jsonl-next.active";
    {
        std::ofstream out(ja, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out.write(j1.data(), static_cast<std::streamsize>(j1.size()));
        out.write(j2.data(), 9);
        out.flush();
        if (!out) return false;
    }
    std::string jsonl_original;
    if (!read_bytes(ja, jsonl_original)) return false;
    { std::ofstream out(jq, std::ios::binary | std::ios::trunc); out << jsonl_sentinel; }
    if (resume_jsonl_rotation(ja, jq, jn, j2, 2, false)) return false;
    std::string jsonl_after, jsonl_quarantine_after;
    jsonl_collision_safe = read_bytes(ja, jsonl_after) &&
        read_bytes(jq, jsonl_quarantine_after) &&
        jsonl_after == jsonl_original &&
        jsonl_quarantine_after == jsonl_sentinel && !fs::exists(jn);

    // Force next-segment creation to fail because its parent directory is absent.
    const fs::path bfa = root / "create-failure-binary.active";
    const fs::path bfq = root / "create-failure-binary.quarantine";
    const fs::path blocked_binary_parent = root / "not-created-binary-parent";
    const fs::path bfn = blocked_binary_parent / "next.active";
    {
        std::ofstream out(bfa, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out.write(reinterpret_cast<const char*>(b1.data()), static_cast<std::streamsize>(b1.size()));
        out.write(reinterpret_cast<const char*>(b2.data()), 7);
        out.flush();
        if (!out) return false;
    }
    std::string binary_failure_original;
    if (!read_bytes(bfa, binary_failure_original)) return false;
    const bool binary_first_attempt = resume_binary_rotation(
        bfa, bfq, bfn, b2, 2, false);
    std::string binary_quarantine_preserved;
    const bool binary_quarantine_read = read_bytes(bfq, binary_quarantine_preserved);
    const bool binary_failed_safely = !binary_first_attempt && !fs::exists(bfa) &&
        !fs::exists(bfn) && binary_quarantine_read &&
        binary_quarantine_preserved == binary_failure_original;
    fs::create_directories(blocked_binary_parent);
    const bool binary_retry_ok = resume_binary_rotation(bfa, bfq, bfn, b2, 2, false);
    std::uint64_t recovered = 0; bool damaged = false;
    binary_creation_failure_safe = binary_failed_safely && binary_retry_ok &&
        recover_binary(bfn, recovered, damaged, 2) && recovered == 1 && !damaged;

    const fs::path jfa = root / "create-failure-jsonl.active";
    const fs::path jfq = root / "create-failure-jsonl.quarantine";
    const fs::path blocked_jsonl_parent = root / "not-created-jsonl-parent";
    const fs::path jfn = blocked_jsonl_parent / "next.active";
    {
        std::ofstream out(jfa, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out.write(j1.data(), static_cast<std::streamsize>(j1.size()));
        out.write(j2.data(), 8);
        out.flush();
        if (!out) return false;
    }
    std::string jsonl_failure_original;
    if (!read_bytes(jfa, jsonl_failure_original)) return false;
    const bool jsonl_first_attempt = resume_jsonl_rotation(
        jfa, jfq, jfn, j2, 2, false);
    std::string jsonl_quarantine_preserved;
    const bool jsonl_quarantine_read = read_bytes(jfq, jsonl_quarantine_preserved);
    const bool jsonl_failed_safely = !jsonl_first_attempt && !fs::exists(jfa) &&
        !fs::exists(jfn) && jsonl_quarantine_read &&
        jsonl_quarantine_preserved == jsonl_failure_original;
    fs::create_directories(blocked_jsonl_parent);
    const bool jsonl_retry_ok = resume_jsonl_rotation(jfa, jfq, jfn, j2, 2, false);
    recovered = 0; damaged = false;
    jsonl_creation_failure_safe = jsonl_failed_safely && jsonl_retry_ok &&
        recover_jsonl(jfn, recovered, damaged, 2) && recovered == 1 && !damaged;

    return binary_collision_safe && jsonl_collision_safe &&
        binary_creation_failure_safe && jsonl_creation_failure_safe;
}

static bool io_failure_self_tests(const fs::path& root,
        bool& write_failure_detected, bool& partial_record_recovered,
        bool& sync_failure_not_confirmed, bool& jsonl_partial_record_recovered,
        bool& jsonl_sync_failure_not_confirmed) {
    // A failed open/write must be reported as failure, never as persisted.
    const fs::path missing_parent = root / "missing-parent" / "cannot-write.bin";
    {
        std::ofstream bad(missing_parent, std::ios::binary | std::ios::trunc);
        bad.write("x", 1);
        bad.flush();
        write_failure_detected = !bad;
    }

    // Simulate a short write after one complete frame; recovery must retain the
    // preceding complete record and flag the trailing partial frame.
    const fs::path partial = root / "fault-partial.bin";
    const auto first = encode(make_event(1));
    const auto second = encode(make_event(2));
    {
        std::ofstream out(partial, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out.write(reinterpret_cast<const char*>(first.data()), static_cast<std::streamsize>(first.size()));
        out.write(reinterpret_cast<const char*>(second.data()), 17);
        out.flush();
        if (!out) return false;
    }
    std::uint64_t recovered = 0;
    bool damaged = false;
    recover_binary(partial, recovered, damaged);
    partial_record_recovered = recovered == 1 && damaged;

    // A successful buffered write followed by injected sync failure is not
    // acknowledged as durable, even if the bytes can be read back immediately.
    const fs::path sync = root / "fault-sync.bin";
    bool write_ok = false;
    {
        std::ofstream out(sync, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out.write(reinterpret_cast<const char*>(first.data()), static_cast<std::streamsize>(first.size()));
        out.flush();
        write_ok = static_cast<bool>(out);
    }
    const bool sync_ok = write_ok && durable_sync(sync, true);
    recovered = 0; damaged = false;
    recover_binary(sync, recovered, damaged);
    sync_failure_not_confirmed = write_ok && !sync_ok && recovered == 1 && !damaged;

    // JSONL: retain the complete first line and reject a deliberately incomplete
    // second line (missing its terminating newline).
    const fs::path jsonl_partial = root / "fault-partial.jsonl";
    const std::string first_line = json_event(make_event(1));
    const std::string second_line = json_event(make_event(2));
    {
        std::ofstream out(jsonl_partial, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out.write(first_line.data(), static_cast<std::streamsize>(first_line.size()));
        out.write(second_line.data(), 19);
        out.flush();
        if (!out) return false;
    }
    recovered = 0; damaged = false;
    recover_jsonl(jsonl_partial, recovered, damaged);
    jsonl_partial_record_recovered = recovered == 1 && damaged;

    // As above, injected sync failure must not become a durable acknowledgement.
    const fs::path jsonl_sync = root / "fault-sync.jsonl";
    bool jsonl_write_ok = false;
    {
        std::ofstream out(jsonl_sync, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out.write(first_line.data(), static_cast<std::streamsize>(first_line.size()));
        out.flush();
        jsonl_write_ok = static_cast<bool>(out);
    }
    const bool jsonl_sync_ok = jsonl_write_ok && durable_sync(jsonl_sync, true);
    recovered = 0; damaged = false;
    recover_jsonl(jsonl_sync, recovered, damaged);
    jsonl_sync_failure_not_confirmed = jsonl_write_ok && !jsonl_sync_ok &&
        recovered == 1 && !damaged;

    return write_failure_detected && partial_record_recovered &&
        sync_failure_not_confirmed && jsonl_partial_record_recovered &&
        jsonl_sync_failure_not_confirmed;
}

int main(int argc, char** argv) {
    if (argc == 6 && std::string(argv[1]) == "--file-writer-child")
        return file_lock_writer_child(argv[2], std::stoi(argv[3]), std::stoi(argv[4]),
            std::string(argv[5]) == "binary") ? 0 : 1;
    if (argc == 4 && std::string(argv[1]) == "--hold-lock-child")
        return hold_file_lock_child(argv[2], argv[3]) ? 0 : 1;
    if (argc == 5 && std::string(argv[1]) == "--sqlite-writer-child")
        return sqlite_process_writer_child(argv[2], std::stoi(argv[3]), std::stoi(argv[4])) ? 0 : 1;
    std::uint64_t count = 20000, batch = 100;
    fs::path output = "native-results.json";
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--events" && i + 1 < argc) count = std::stoull(argv[++i]);
        else if (arg == "--batch" && i + 1 < argc) batch = std::stoull(argv[++i]);
        else if (arg == "--output" && i + 1 < argc) output = argv[++i];
        else { std::cerr << "Usage: native_journal_benchmark [--events N] [--batch N] [--output FILE]\n"; return 2; }
    }
    if (!count || !batch) return 2;
    const fs::path root = fs::temp_directory_path() / "diagnostics-native-journal";
    fs::remove_all(root); fs::create_directories(root);
    std::vector<std::string> rows;
    for (const bool binary : {true, false}) {
        const auto path = root / (binary ? "events.bin" : "events.jsonl");
        double seconds = 0; std::vector<double> append_us, durable_us;
        std::uint64_t recovered = 0; bool damaged = false;
        if (!run_file_backend(path, count, batch, binary, seconds, append_us, durable_us, recovered, damaged)) return 3;
        rows.push_back(result_json(binary ? "binary_append_only" : "jsonl", count, recovered,
            fs::file_size(path), seconds, append_us, durable_us, damaged));
    }
    {
        const auto path = root / "events.sqlite3";
        double seconds = 0; std::vector<double> append_us, durable_us; std::uint64_t recovered = 0;
        if (!run_sqlite(path, count, batch, seconds, append_us, durable_us, recovered)) return 4;
        std::uintmax_t bytes = 0;
        for (const auto& entry : fs::directory_iterator(root))
            if (entry.path().filename().string().find("events.sqlite3") == 0) bytes += entry.file_size();
        rows.push_back(result_json("sqlite_wal_full", count, recovered, bytes,
            seconds, append_us, durable_us, false));
    }
    bool truncation_ok = false, crc_ok = false, jsonl_tail_ok = false;
    if (!run_recovery_self_tests(root, count, truncation_ok, crc_ok, jsonl_tail_ok)) return 6;
    bool sqlite_integrity_ok = false, sqlite_corruption_detected = false, sqlite_rollback_ok = false;
    bool sqlite_concurrent_writers_ok = false, sqlite_concurrent_reader_ok = false;
    bool sqlite_concurrent_processes_ok = false;
    bool binary_multiprocess_recovery = false, jsonl_multiprocess_recovery = false;
    bool jsonl_multiprocess_incomplete_tail_detected = false;
    const bool binary_forced_kill_releases_lock = forced_lock_release_test(root, argv[0], true);
    const bool jsonl_forced_kill_releases_lock = forced_lock_release_test(root, argv[0], false);
    const bool binary_lock_timeout = terminate_lock_holder(argv[0],
        root / "timeout-bin.lock", root / "timeout-bin.ready");
    const bool jsonl_lock_timeout = terminate_lock_holder(argv[0],
        root / "timeout-jsonl.lock", root / "timeout-jsonl.ready");
    std::uint64_t binary_truncation_positions = 0, jsonl_truncation_positions = 0;
    bool binary_all_truncation_positions_ok = false, jsonl_all_truncation_positions_ok = false;
    const bool exhaustive_truncation_ok = exhaustive_truncation_self_tests(root,
        binary_truncation_positions, jsonl_truncation_positions,
        binary_all_truncation_positions_ok, jsonl_all_truncation_positions_ok);
    if (!exhaustive_truncation_ok) return 10;
    bool binary_quarantine_ok = false, binary_resume_ok = false;
    bool jsonl_quarantine_ok = false, jsonl_resume_ok = false;
    const bool segment_rotation_ok = segment_rotation_self_tests(root,
        binary_quarantine_ok, binary_resume_ok, jsonl_quarantine_ok, jsonl_resume_ok);
    if (!segment_rotation_ok) return 11;
    bool binary_restart_idempotent = false, jsonl_restart_idempotent = false;
    const bool rotation_idempotence_ok = rotation_idempotence_self_tests(root,
        binary_restart_idempotent, jsonl_restart_idempotent);
    if (!rotation_idempotence_ok) return 12;
    bool binary_quarantine_collision_safe = false, jsonl_quarantine_collision_safe = false;
    bool binary_creation_failure_safe = false, jsonl_creation_failure_safe = false;
    const bool rotation_failures_ok = rotation_failure_self_tests(root,
        binary_quarantine_collision_safe, jsonl_quarantine_collision_safe,
        binary_creation_failure_safe, jsonl_creation_failure_safe);
    if (!rotation_failures_ok) return 13;
    bool write_failure_detected = false, partial_record_recovered = false;
    bool sync_failure_not_confirmed = false;
    bool jsonl_partial_record_recovered = false, jsonl_sync_failure_not_confirmed = false;
    const bool io_failure_tests = io_failure_self_tests(root, write_failure_detected,
        partial_record_recovered, sync_failure_not_confirmed,
        jsonl_partial_record_recovered, jsonl_sync_failure_not_confirmed);
    if (!binary_forced_kill_releases_lock || !jsonl_forced_kill_releases_lock ||
        !binary_lock_timeout || !jsonl_lock_timeout || !io_failure_tests) return 9;
    bool binary_multiprocess_tail_unused = false;
    const bool binary_multiprocess_ok = file_lock_multiprocess_test(root, argv[0], true,
        binary_multiprocess_recovery, binary_multiprocess_tail_unused);
    const bool jsonl_multiprocess_ok = file_lock_multiprocess_test(root, argv[0], false,
        jsonl_multiprocess_recovery, jsonl_multiprocess_incomplete_tail_detected);
    if (!binary_multiprocess_ok || !jsonl_multiprocess_ok) return 8;
    if (!run_sqlite_self_tests(root, root / "events.sqlite3", sqlite_integrity_ok,
            sqlite_corruption_detected, sqlite_rollback_ok, sqlite_concurrent_writers_ok,
            sqlite_concurrent_reader_ok, sqlite_concurrent_processes_ok, argv[0])) return 7;

    std::ofstream out(output);
    if (!out) return 5;
    out << "{\"classification\":\"experimental_native_C++_journal_comparison_not_Runtime\","
        << "\"compiler\":\"" << DIAG_COMPILER_VERSION << "\",\"events\":" << count
        << ",\"batch_size\":" << batch
        << ",\"recovery_self_tests\":{\"binary_truncated_tail\":" << (truncation_ok ? "true" : "false")
        << ",\"binary_crc_corruption\":" << (crc_ok ? "true" : "false")
        << ",\"jsonl_incomplete_tail\":" << (jsonl_tail_ok ? "true" : "false")
        << "},\"sqlite_self_tests\":{\"integrity_check\":" << (sqlite_integrity_ok ? "true" : "false")
        << ",\"corruption_detected\":" << (sqlite_corruption_detected ? "true" : "false")
        << ",\"uncommitted_transaction_rollback\":" << (sqlite_rollback_ok ? "true" : "false")
        << ",\"concurrent_writers\":" << (sqlite_concurrent_writers_ok ? "true" : "false")
        << ",\"concurrent_reader\":" << (sqlite_concurrent_reader_ok ? "true" : "false")
        << ",\"concurrent_processes\":" << (sqlite_concurrent_processes_ok ? "true" : "false")
        << "},\"file_lock_self_tests\":{\"binary_multiprocess\":" << (binary_multiprocess_ok ? "true" : "false")
        << ",\"binary_recovery_complete\":" << (binary_multiprocess_recovery ? "true" : "false")
        << ",\"jsonl_multiprocess\":" << (jsonl_multiprocess_ok ? "true" : "false")
        << ",\"jsonl_recovery_complete\":" << (jsonl_multiprocess_recovery ? "true" : "false")
        << ",\"jsonl_incomplete_tail_detected\":" << (jsonl_multiprocess_incomplete_tail_detected ? "true" : "false")
        << ",\"binary_forced_termination_releases_lock\":" << (binary_forced_kill_releases_lock ? "true" : "false")
        << ",\"jsonl_forced_termination_releases_lock\":" << (jsonl_forced_kill_releases_lock ? "true" : "false")
        << ",\"binary_lock_timeout_bounded\":" << (binary_lock_timeout ? "true" : "false")
        << ",\"jsonl_lock_timeout_bounded\":" << (jsonl_lock_timeout ? "true" : "false")
        << ",\"write_failure_detected\":" << (write_failure_detected ? "true" : "false")
        << ",\"partial_record_recovered\":" << (partial_record_recovered ? "true" : "false")
        << ",\"sync_failure_not_confirmed\":" << (sync_failure_not_confirmed ? "true" : "false")
        << ",\"jsonl_partial_record_recovered\":" << (jsonl_partial_record_recovered ? "true" : "false")
        << ",\"jsonl_sync_failure_not_confirmed\":" << (jsonl_sync_failure_not_confirmed ? "true" : "false")
        << ",\"binary_exhaustive_truncation\":" << (binary_all_truncation_positions_ok ? "true" : "false")
        << ",\"binary_truncation_positions_tested\":" << binary_truncation_positions
        << ",\"jsonl_exhaustive_truncation\":" << (jsonl_all_truncation_positions_ok ? "true" : "false")
        << ",\"jsonl_truncation_positions_tested\":" << jsonl_truncation_positions
        << ",\"binary_quarantine_preserved\":" << (binary_quarantine_ok ? "true" : "false")
        << ",\"binary_new_segment_valid\":" << (binary_resume_ok ? "true" : "false")
        << ",\"jsonl_quarantine_preserved\":" << (jsonl_quarantine_ok ? "true" : "false")
        << ",\"jsonl_new_segment_valid\":" << (jsonl_resume_ok ? "true" : "false")
        << ",\"binary_restart_idempotent\":" << (binary_restart_idempotent ? "true" : "false")
        << ",\"jsonl_restart_idempotent\":" << (jsonl_restart_idempotent ? "true" : "false")
        << ",\"binary_quarantine_collision_safe\":" << (binary_quarantine_collision_safe ? "true" : "false")
        << ",\"jsonl_quarantine_collision_safe\":" << (jsonl_quarantine_collision_safe ? "true" : "false")
        << ",\"binary_creation_failure_safe\":" << (binary_creation_failure_safe ? "true" : "false")
        << ",\"jsonl_creation_failure_safe\":" << (jsonl_creation_failure_safe ? "true" : "false")
        << "},\"results\":[";
    for (std::size_t i = 0; i < rows.size(); ++i) { if (i) out << ","; out << rows[i]; }
    out << "],\"notes\":[\"Binary and JSONL use fdatasync/FlushFileBuffers once per batch; SQLite uses WAL synchronous=FULL and one transaction per batch.\","
        << "\"Append-call latency and batch durability latency are separate distributions.\","
        << "\"Synthetic allowlisted integer fields only; no application payload or personal data.\","
        << "\"This is an experimental benchmark, not the Runtime implementation or a backend decision.\"]}\n";
    std::cout << "Wrote " << output << "\n";
    return 0;
}
