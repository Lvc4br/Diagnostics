#include <cstddef>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <string>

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
    std::uint8_t correlation_id[16];
    std::uint32_t checksum;
};
#pragma pack(pop)

static_assert(sizeof(DiskEvent) == 72, "journal format layout changed");

static std::uint32_t crc32(const std::uint8_t* data, std::size_t size) {
    std::uint32_t crc = UINT32_C(0xffffffff);
    for (std::size_t i = 0; i < size; ++i) {
        crc ^= data[i];
        for (unsigned bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ (UINT32_C(0xedb88320) & (0u - (crc & 1u)));
    }
    return ~crc;
}

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "Usage: diag_inspect <events.bin>\n";
        return 2;
    }
    std::ifstream in(argv[1], std::ios::binary);
    if (!in) {
        std::cerr << "Cannot open journal.\n";
        return 3;
    }
    std::uint64_t expected = 1;
    std::uint64_t valid = 0;
    DiskEvent event{};
    while (in.read(reinterpret_cast<char*>(&event), sizeof(event))) {
        const auto checksum = crc32(reinterpret_cast<const std::uint8_t*>(&event),
                                    offsetof(DiskEvent, checksum));
        if (event.magic != UINT32_C(0x47445445) || event.version != 1 ||
            event.size != sizeof(DiskEvent) || event.sequence != expected ||
            event.checksum != checksum) {
            std::cerr << "INVALID record at sequence " << expected
                      << "; original file was not modified.\n";
            return 4;
        }
        std::cout << "seq=" << event.sequence
                  << " utc_ms=" << event.timestamp_utc_ms
                  << " event=" << event.event_code
                  << " severity=" << event.severity
                  << " operation=" << event.operation_code
                  << " result=" << event.result_code
                  << " duration_ms=" << event.duration_ms << '\n';
        ++expected;
        ++valid;
    }
    if (in.gcount() != 0) {
        std::cerr << "INVALID record: truncated tail at sequence " << expected
                  << "; original file was not modified.\n";
        return 4;
    }
    if (!in.eof()) {
        std::cerr << "I/O error while reading journal.\n";
        return 5;
    }
    if (valid == 0) std::cout << "No events.\n";
    std::cout << "Validated records: " << valid << '\n';
    return 0;
}
