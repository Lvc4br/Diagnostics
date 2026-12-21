#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>
#include <cstring>

namespace fs = std::filesystem;
namespace {
constexpr std::uint32_t kMagic = 0x47535044u;
#pragma pack(push, 1)
struct Frame {
    std::uint32_t magic; std::uint16_t version; std::uint16_t type; std::uint32_t size;
    std::uint8_t instance_id[16]; std::uint8_t session_id[16]; std::uint64_t sequence;
    std::uint8_t event_id[16]; std::uint64_t timestamp_utc_ms; std::uint32_t event_code;
    std::uint32_t severity; std::uint32_t operation_code; std::int32_t result_code;
    std::uint64_t duration_ms; std::uint32_t checksum;
};
#pragma pack(pop)
std::uint32_t crc32(const std::uint8_t* p, std::size_t n) {
    std::uint32_t crc = 0xffffffffu;
    for (std::size_t i=0;i<n;++i) { crc ^= p[i]; for(int b=0;b<8;++b) crc=(crc>>1)^(0xedb88320u&(0u-(crc&1u))); }
    return ~crc;
}
bool exchange(HANDLE pipe, Frame& f) {
    DWORD n=0; if(!WriteFile(pipe,&f,sizeof(f),&n,nullptr)||n!=sizeof(f)) return false;
    Frame reply{}; DWORD got=0; if(!ReadFile(pipe,&reply,sizeof(reply),&got,nullptr)||got!=sizeof(reply)) return false;
    return reply.magic==kMagic && reply.version==2 && reply.size==sizeof(Frame) &&
        reply.checksum==crc32(reinterpret_cast<const std::uint8_t*>(&reply),offsetof(Frame,checksum)) &&
        ((f.type==1 && reply.type==2)||(f.type==3 && reply.type==4)) &&
        (f.type!=3 || reply.sequence==f.sequence);
}
void finish(Frame& f) { f.magic=kMagic; f.version=2; f.size=sizeof(Frame); f.checksum=crc32(reinterpret_cast<const std::uint8_t*>(&f),offsetof(Frame,checksum)); }
}
int wmain(int argc, wchar_t** argv) {
    if(argc!=3) return 2;
    const std::wstring pipe_name=L"\\\\.\\pipe\\Diagnostics.smoke."+std::to_wstring(GetCurrentProcessId())+L"."+std::to_wstring(GetTickCount64());
    const fs::path directory(argv[2]); std::error_code ec; fs::remove_all(directory,ec); fs::create_directories(directory,ec);
    std::wstring command=L"\""+std::wstring(argv[1])+L"\" \""+pipe_name+L"\" \""+directory.wstring()+L"\" --once";
    STARTUPINFOW si{}; si.cb=sizeof(si); PROCESS_INFORMATION pi{};
    if(!CreateProcessW(nullptr,command.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&si,&pi)) { std::wcerr<<L"CreateProcess failed: "<<GetLastError()<<L"\\n"; return 3; }
    HANDLE pipe=INVALID_HANDLE_VALUE;
    for(int i=0;i<100;++i) {
        if(WaitNamedPipeW(pipe_name.c_str(),100)) { pipe=CreateFileW(pipe_name.c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_EXISTING,0,nullptr); if(pipe!=INVALID_HANDLE_VALUE) break; }
        Sleep(50);
    }
    if(pipe==INVALID_HANDLE_VALUE) { std::wcerr<<L"Pipe connect failed: "<<GetLastError()<<L"\\n"; TerminateProcess(pi.hProcess,9); CloseHandle(pi.hThread); CloseHandle(pi.hProcess); return 4; }
    Frame hello{}; hello.type=1;
    for(int i=0;i<16;++i) { hello.instance_id[i]=static_cast<std::uint8_t>(i+1); hello.session_id[i]=static_cast<std::uint8_t>(i+33); }
    finish(hello);
    bool ok=exchange(pipe,hello);
    Frame event{}; event.type=3; event.sequence=1; event.event_code=1; event.severity=1;
    event.timestamp_utc_ms=GetTickCount64();
    for(int i=0;i<16;++i) { event.instance_id[i]=hello.instance_id[i]; event.session_id[i]=hello.session_id[i]; }
    std::memcpy(event.event_id, hello.instance_id, sizeof(event.event_id));
    std::uint64_t identity_tail = 0;
    std::memcpy(&identity_tail, hello.instance_id + 8, sizeof(identity_tail));
    identity_tail ^= event.sequence;
    std::memcpy(event.event_id + 8, &identity_tail, sizeof(identity_tail));
    finish(event); ok=ok&&exchange(pipe,event);
    CloseHandle(pipe);
    const DWORD waited=WaitForSingleObject(pi.hProcess,5000);
    DWORD exit_code=99; GetExitCodeProcess(pi.hProcess,&exit_code);
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    const fs::path journal=directory/L"supervisor-events.bin";
    const auto journal_bytes = fs::exists(journal) ? fs::file_size(journal) : 0;
    if (!(ok && waited==WAIT_OBJECT_0 && exit_code==0 && journal_bytes==sizeof(Frame))) {
        std::wcerr << L"Smoke failed: exchange=" << ok << L", wait=" << waited
                   << L", supervisor_exit=" << exit_code << L", journal_bytes=" << journal_bytes << std::endl;
        return 5;
    }
    return 0;
}
