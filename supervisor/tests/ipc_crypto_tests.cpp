#include "ipc_crypto.h"

#include <array>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <string>

using diagnostics::ipc::crypto::hkdf_sha256;
using diagnostics::ipc::crypto::hmac_sha256;

namespace {

bool decode_hex(const char* input, std::uint8_t* output, std::size_t output_size) {
    const std::string text(input);
    if (text.size() != output_size * 2) return false;
    for (std::size_t i = 0; i < output_size; ++i) {
        unsigned value = 0;
        try {
            value = static_cast<unsigned>(std::stoul(text.substr(i * 2, 2), nullptr, 16));
        } catch (...) {
            return false;
        }
        output[i] = static_cast<std::uint8_t>(value);
    }
    return true;
}

bool equal_hex(const std::uint8_t* actual, std::size_t size, const char* expected) {
    std::array<std::uint8_t, 1024> decoded{};
    return size <= decoded.size() && decode_hex(expected, decoded.data(), size) &&
           std::memcmp(actual, decoded.data(), size) == 0;
}

bool test_hmac_rfc4231_case1() {
    std::array<std::uint8_t, 20> key{};
    key.fill(0x0b);
    constexpr char message[] = "Hi There";
    std::array<std::uint8_t, 32> output{};
    return hmac_sha256(key.data(), key.size(),
                       reinterpret_cast<const std::uint8_t*>(message),
                       sizeof(message) - 1, output.data()) &&
           equal_hex(output.data(), output.size(),
             "b0344c61d8db38535ca8afceaf0bf12b881dc200c9833da726e9376c2e32cff7");
}

bool test_hkdf_rfc5869_case1() {
    std::array<std::uint8_t, 22> ikm{};
    ikm.fill(0x0b);
    std::array<std::uint8_t, 13> salt{};
    std::array<std::uint8_t, 10> info{};
    for (std::size_t i = 0; i < salt.size(); ++i) salt[i] = static_cast<std::uint8_t>(i);
    for (std::size_t i = 0; i < info.size(); ++i) info[i] = static_cast<std::uint8_t>(0xf0 + i);

    std::array<std::uint8_t, 42> output{};
    return decode_hex("000102030405060708090a0b0c", salt.data(), salt.size()) &&
           hkdf_sha256(ikm.data(), ikm.size(), salt.data(), salt.size(),
                       info.data(), info.size(), output.data(), output.size()) &&
           equal_hex(output.data(), output.size(),
             "3cb25f25faacd57a90434f64d0362f2a2d2d0a90cf1a5a4c5db02d56ecc4c5bf34007208d5b887185865");
}

bool test_bounds_and_failure_zeroing() {
    std::array<std::uint8_t, 32> ikm{};
    std::array<std::uint8_t, 32> output{};
    output.fill(0xaa);
    if (hkdf_sha256(ikm.data(), ikm.size(), nullptr, 0, nullptr, 0,
                    output.data(), 255 * 32 + 1)) return false;
    for (const auto value : output) if (value != 0xaa) return false;

    output.fill(0xaa);
    if (hmac_sha256(nullptr, 1, nullptr, 0, output.data())) return false;
    for (const auto value : output) if (value != 0) return false;
    return true;
}

} // namespace

int main() {
    if (!test_hmac_rfc4231_case1()) {
        std::cerr << "HMAC-SHA-256 RFC 4231 test failed\n";
        return 1;
    }
    if (!test_hkdf_rfc5869_case1()) {
        std::cerr << "HKDF-SHA-256 RFC 5869 test failed\n";
        return 2;
    }
    if (!test_bounds_and_failure_zeroing()) {
        std::cerr << "Crypto input bounds/failure behavior test failed\n";
        return 3;
    }
    std::cout << "IPC crypto known-answer tests passed\n";
    return 0;
}
