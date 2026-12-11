#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>
#include <sqlite3.h>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

struct Event {
    std::uint64_t sequence, timestamp_ns, correlation_id;
    std::uint32_t event_code, operation_code, result_code, duration_us, severity, reserved;
};
static_assert(sizeof(Event) == 48, "Unexpected event record layout");

static std::uint64_t now_ns() {
    return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(
        Clock::now().time_since_epoch()).count());
}
static bool durable_sync(const fs::path& path) {
#ifdef _WIN32
    HANDLE h = CreateFileW(path.wstring().c_str(), GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
        OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    const BOOL ok = FlushFileBuffers(h); CloseHandle(h); return ok != 0;
#else
    const int fd = ::open(path.c_str(), O_WRONLY);
    if (fd < 0) return false;
    const int rc = ::fsync(fd); ::close(fd); return rc == 0;
#endif
}
static std::uint32_t crc32(const unsigned char* data, std::size_t n) {
    std::uint32_t crc=0xFFFFFFFFu;
    for(std::size_t i=0;i<n;++i){ crc^=data[i]; for(int b=0;b<8;++b) crc=(crc>>1)^(0xEDB88320u&(0u-(crc&1u))); }
    return ~crc;
}
static std::array<double,3> percentiles(std::vector<double> v) {
    std::sort(v.begin(),v.end());
    auto at=[&](double p){ return v.empty()?0.0:v[static_cast<std::size_t>(p*(v.size()-1))]; };
    return {at(.50),at(.95),at(.99)};
}
struct Result {
    std::string backend; std::size_t events=0,recovered=0; std::uintmax_t bytes=0;
    double seconds=0,p50=0,p95=0,p99=0; bool sync_ok=false;
};
static void set_percentiles(Result& r,std::vector<double>&& v){auto p=percentiles(std::move(v));r.p50=p[0];r.p95=p[1];r.p99=p[2];}

static Result run_binary(const fs::path& path,std::size_t count,std::size_t batch) {
    Result r; r.backend="binary_append_only"; std::ofstream out(path,std::ios::binary|std::ios::trunc);
    const char magic[8]={'D','G','J','N','L','0','1','\0'}; out.write(magic,8);
    std::vector<double> latency; latency.reserve(count); const auto start=Clock::now(); bool batch_sync_ok=true;
    for(std::size_t i=0;i<count;++i){
        Event e{i+1,now_ns(),(i%97)+1,1001,2001,static_cast<std::uint32_t>(i%4),1250,2,0};
        const auto t=Clock::now(); const auto sum=crc32(reinterpret_cast<const unsigned char*>(&e),sizeof(e));
        out.write(reinterpret_cast<const char*>(&e),sizeof(e)); out.write(reinterpret_cast<const char*>(&sum),sizeof(sum));
        latency.push_back(std::chrono::duration<double,std::micro>(Clock::now()-t).count());
        if((i+1)%batch==0){ out.flush(); if(!out || !durable_sync(path)){batch_sync_ok=false;break;} } if(!out) break;
    }
    out.flush();out.close();r.seconds=std::chrono::duration<double>(Clock::now()-start).count();
    r.sync_ok=batch_sync_ok && durable_sync(path); std::ifstream in(path,std::ios::binary); char header[8]{};in.read(header,8);
    while(in){Event e{};std::uint32_t sum=0;in.read(reinterpret_cast<char*>(&e),sizeof(e));if(!in)break;
        in.read(reinterpret_cast<char*>(&sum),sizeof(sum));if(!in||sum!=crc32(reinterpret_cast<const unsigned char*>(&e),sizeof(e)))break;++r.recovered;}
    r.events=r.recovered;r.bytes=fs::file_size(path);set_percentiles(r,std::move(latency));return r;
}
static Result run_jsonl(const fs::path& path,std::size_t count,std::size_t batch) {
    Result r;r.backend="jsonl";std::ofstream out(path,std::ios::binary|std::ios::trunc);
    std::vector<double> latency;latency.reserve(count);const auto start=Clock::now();bool batch_sync_ok=true;
    for(std::size_t i=0;i<count;++i){const auto t=Clock::now();
        out<<"{\"seq\":"<<(i+1)<<",\"ts\":"<<now_ns()<<",\"corr\":"<<((i%97)+1)
           <<",\"event\":1001,\"op\":2001,\"result\":"<<(i%4)
           <<",\"duration_us\":1250,\"severity\":2}\n";
        latency.push_back(std::chrono::duration<double,std::micro>(Clock::now()-t).count());
        if((i+1)%batch==0){out.flush();if(!out||!durable_sync(path)){batch_sync_ok=false;break;}}if(!out)break;
    }
    out.flush();out.close();r.seconds=std::chrono::duration<double>(Clock::now()-start).count();
    r.sync_ok=batch_sync_ok&&durable_sync(path);std::ifstream in(path);std::string line;while(std::getline(in,line))if(!line.empty()&&line.back()=='}')++r.recovered;
    r.events=r.recovered;r.bytes=fs::file_size(path);set_percentiles(r,std::move(latency));return r;
}
static Result run_sqlite(const fs::path& path,std::size_t count,std::size_t batch) {
    Result r;r.backend="sqlite_wal_full";sqlite3* db=nullptr;
    if(sqlite3_open(path.string().c_str(),&db)!=SQLITE_OK){if(db)sqlite3_close(db);throw std::runtime_error("sqlite open failed");}
    char* err=nullptr;
    const char* schema="PRAGMA journal_mode=WAL; PRAGMA synchronous=FULL; CREATE TABLE events(seq INTEGER PRIMARY KEY,ts INTEGER,corr INTEGER,event INTEGER,op INTEGER,result INTEGER,duration_us INTEGER,severity INTEGER);";
    if(sqlite3_exec(db,schema,nullptr,nullptr,&err)!=SQLITE_OK){std::string m=err?err:"schema failed";sqlite3_free(err);sqlite3_close(db);throw std::runtime_error(m);}
    sqlite3_stmt* stmt=nullptr;sqlite3_prepare_v2(db,"INSERT INTO events VALUES(?,?,?,?,?,?,?,?)",-1,&stmt,nullptr);
    std::vector<double> latency;latency.reserve(count);const auto start=Clock::now();
    for(std::size_t i=0;i<count;++i){
        if(i%batch==0&&sqlite3_exec(db,"BEGIN IMMEDIATE",nullptr,nullptr,nullptr)!=SQLITE_OK)break;
        const auto t=Clock::now();sqlite3_bind_int64(stmt,1,static_cast<sqlite3_int64>(i+1));
        sqlite3_bind_int64(stmt,2,static_cast<sqlite3_int64>(now_ns()));sqlite3_bind_int64(stmt,3,static_cast<sqlite3_int64>((i%97)+1));
        sqlite3_bind_int(stmt,4,1001);sqlite3_bind_int(stmt,5,2001);sqlite3_bind_int(stmt,6,static_cast<int>(i%4));
        sqlite3_bind_int(stmt,7,1250);sqlite3_bind_int(stmt,8,2);const int rc=sqlite3_step(stmt);
        sqlite3_reset(stmt);sqlite3_clear_bindings(stmt);latency.push_back(std::chrono::duration<double,std::micro>(Clock::now()-t).count());
        if(rc!=SQLITE_DONE)break;
        if((i+1)%batch==0||i+1==count)if(sqlite3_exec(db,"COMMIT",nullptr,nullptr,nullptr)!=SQLITE_OK)break;
    }
    sqlite3_exec(db,"PRAGMA wal_checkpoint(TRUNCATE)",nullptr,nullptr,nullptr);
    r.seconds=std::chrono::duration<double>(Clock::now()-start).count();sqlite3_finalize(stmt);
    sqlite3_stmt* q=nullptr;sqlite3_prepare_v2(db,"SELECT COUNT(*) FROM events",-1,&q,nullptr);
    if(sqlite3_step(q)==SQLITE_ROW)r.recovered=static_cast<std::size_t>(sqlite3_column_int64(q,0));
    sqlite3_finalize(q);sqlite3_close(db);r.sync_ok=durable_sync(path);r.events=r.recovered;r.bytes=fs::file_size(path);
    set_percentiles(r,std::move(latency));return r;
}
int main(int argc,char** argv){
    std::size_t count=10000,batch=100;
    for(int i=1;i<argc;++i){if(std::string(argv[i])=="--events"&&i+1<argc)count=std::strtoull(argv[++i],nullptr,10);
        else if(std::string(argv[i])=="--batch"&&i+1<argc)batch=std::strtoull(argv[++i],nullptr,10);}
    if(!count||!batch){std::cerr<<"events and batch must be positive\n";return 2;}
    const fs::path dir="native-journal-output";fs::create_directories(dir);
    try{
        const std::array<Result,3> rs={run_binary(dir/"events.bin",count,batch),run_jsonl(dir/"events.jsonl",count,batch),run_sqlite(dir/"events.sqlite",count,batch)};
        std::cout<<"backend,events,recovered,bytes,seconds,events_per_second,p50_us,p95_us,p99_us,durable_sync_ok\n";
        for(const auto& r:rs){const double rate=r.seconds>0?r.events/r.seconds:0;
            std::cout<<r.backend<<","<<r.events<<","<<r.recovered<<","<<r.bytes<<","<<r.seconds<<","<<rate<<","<<r.p50<<","<<r.p95<<","<<r.p99<<","<<(r.sync_ok?"true":"false")<<"\n";
            if(r.recovered!=count||!r.sync_ok)return 3;}
    }catch(const std::exception& e){std::cerr<<"benchmark error: "<<e.what()<<"\n";return 4;}
    return 0;
}
