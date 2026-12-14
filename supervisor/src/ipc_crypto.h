#pragma once

#include <cstddef>
#include <cstdint>

namespace diagnostics::ipc::crypto {

constexpr std::size_t kSha256Size = 32;
constexpr std::size_t kHkdfSha256MaxOutput = 255 * kSha256Size;

// Windows CNG system-preferred RNG. On failure, a valid output buffer is zeroed.
bool random_bytes(std::uint8_t* output, std::size_t output_size) noexcept;

// Compares equal-length byte strings without data-dependent early exit.
// Length is public metadata and is checked before reading either buffer.
bool constant_time_equal(
    const std::uint8_t* left,
    const std::uint8_t* right,
    std::size_t size) noexcept;

// Windows CNG-backed HMAC-SHA-256. Returns false on invalid input or CNG failure.
// Input and output buffers must not overlap. No secret material is persisted.
bool hmac_sha256(
    const std::uint8_t* key,
    std::size_t key_size,
    const std::uint8_t* data,
    std::size_t data_size,
    std::uint8_t output[kSha256Size]) noexcept;

// RFC 5869 HKDF-SHA-256. Empty salt is treated as HashLen zero bytes.
// Output is limited to 255 * HashLen bytes. Input/output buffers must not overlap.
bool hkdf_sha256(
    const std::uint8_t* input_key_material,
    std::size_t input_key_material_size,
    const std::uint8_t* salt,
    std::size_t salt_size,
    const std::uint8_t* info,
    std::size_t info_size,
    std::uint8_t* output,
    std::size_t output_size) noexcept;

} // namespace diagnostics::ipc::crypto
