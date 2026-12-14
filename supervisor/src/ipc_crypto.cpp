#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>

#include "ipc_crypto.h"

#include <algorithm>
#include <climits>
#include <cstring>
#include <vector>

#pragma comment(lib, "bcrypt.lib")

namespace diagnostics::ipc::crypto {
namespace {

bool valid_buffer(const std::uint8_t* data, std::size_t size) noexcept {
    return data != nullptr || size == 0;
}

void clear_bytes(void* data, std::size_t size) noexcept {
    if (data != nullptr && size != 0) {
        SecureZeroMemory(data, size);
    }
}

} // namespace

bool random_bytes(std::uint8_t* output, std::size_t output_size) noexcept {
    if (output == nullptr && output_size != 0) {
        return false;
    }
    std::size_t offset = 0;
    while (offset < output_size) {
        const std::size_t remaining = output_size - offset;
        const ULONG chunk = static_cast<ULONG>((std::min)(
            remaining, static_cast<std::size_t>(ULONG_MAX)));
        if (!BCRYPT_SUCCESS(BCryptGenRandom(
                nullptr, reinterpret_cast<PUCHAR>(output + offset),
                chunk, BCRYPT_USE_SYSTEM_PREFERRED_RNG))) {
            clear_bytes(output, output_size);
            return false;
        }
        offset += chunk;
    }
    return true;
}

bool constant_time_equal(
    const std::uint8_t* left,
    const std::uint8_t* right,
    std::size_t size) noexcept {
    if (!valid_buffer(left, size) || !valid_buffer(right, size)) {
        return false;
    }
    volatile std::uint8_t difference = 0;
    for (std::size_t i = 0; i < size; ++i) {
        difference = static_cast<std::uint8_t>(
            difference | static_cast<std::uint8_t>(left[i] ^ right[i]));
    }
    return difference == 0;
}

bool hmac_sha256(
    const std::uint8_t* key,
    std::size_t key_size,
    const std::uint8_t* data,
    std::size_t data_size,
    std::uint8_t output[kSha256Size]) noexcept {
    if (output == nullptr) {
        return false;
    }
    if (!valid_buffer(key, key_size) || !valid_buffer(data, data_size) ||
        key_size > ULONG_MAX || data_size > ULONG_MAX) {
        clear_bytes(output, kSha256Size);
        return false;
    }

    BCRYPT_ALG_HANDLE algorithm = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    std::vector<std::uint8_t> hash_object;
    bool success = false;

    if (!BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(
            &algorithm, BCRYPT_SHA256_ALGORITHM, nullptr,
            BCRYPT_ALG_HANDLE_HMAC_FLAG))) {
        clear_bytes(output, kSha256Size);
        return false;
    }

    DWORD object_size = 0;
    DWORD result_size = 0;
    if (!BCRYPT_SUCCESS(BCryptGetProperty(
            algorithm, BCRYPT_OBJECT_LENGTH,
            reinterpret_cast<PUCHAR>(&object_size), sizeof(object_size),
            &result_size, 0)) || object_size == 0) {
        BCryptCloseAlgorithmProvider(algorithm, 0);
        clear_bytes(output, kSha256Size);
        return false;
    }

    try {
        hash_object.resize(object_size);
        if (!BCRYPT_SUCCESS(BCryptCreateHash(
                algorithm, &hash, hash_object.data(), object_size,
                const_cast<PUCHAR>(reinterpret_cast<const UCHAR*>(key)),
                static_cast<ULONG>(key_size), 0))) {
            throw 1;
        }

        if (data_size != 0 &&
            !BCRYPT_SUCCESS(BCryptHashData(
                hash, const_cast<PUCHAR>(reinterpret_cast<const UCHAR*>(data)),
                static_cast<ULONG>(data_size), 0))) {
            throw 1;
        }

        success = BCRYPT_SUCCESS(BCryptFinishHash(
            hash, reinterpret_cast<PUCHAR>(output),
            static_cast<ULONG>(kSha256Size), 0));
    } catch (...) {
        success = false;
    }

    if (hash != nullptr) {
        BCryptDestroyHash(hash);
    }
    clear_bytes(hash_object.data(), hash_object.size());
    BCryptCloseAlgorithmProvider(algorithm, 0);

    if (!success) {
        clear_bytes(output, kSha256Size);
    }
    return success;
}

bool hkdf_sha256(
    const std::uint8_t* input_key_material,
    std::size_t input_key_material_size,
    const std::uint8_t* salt,
    std::size_t salt_size,
    const std::uint8_t* info,
    std::size_t info_size,
    std::uint8_t* output,
    std::size_t output_size) noexcept {
    if (output_size > kHkdfSha256MaxOutput) {
        return false;
    }
    if (output == nullptr && output_size != 0) {
        return false;
    }
    if (!valid_buffer(input_key_material, input_key_material_size) ||
        input_key_material_size == 0 || !valid_buffer(salt, salt_size) ||
        !valid_buffer(info, info_size) ||
        info_size > ULONG_MAX - kSha256Size - 1) {
        clear_bytes(output, output_size);
        return false;
    }
    if (output_size == 0) {
        return true;
    }

    std::uint8_t zero_salt[kSha256Size]{};
    std::uint8_t pseudorandom_key[kSha256Size]{};
    std::uint8_t previous_block[kSha256Size]{};
    const std::uint8_t* effective_salt = salt_size == 0 ? zero_salt : salt;
    const std::size_t effective_salt_size = salt_size == 0 ? sizeof(zero_salt) : salt_size;

    if (!hmac_sha256(effective_salt, effective_salt_size,
                     input_key_material, input_key_material_size,
                     pseudorandom_key)) {
        clear_bytes(output, output_size);
        clear_bytes(zero_salt, sizeof(zero_salt));
        return false;
    }

    std::size_t written = 0;
    std::size_t previous_size = 0;
    std::uint8_t counter = 1;
    bool success = false;
    std::vector<std::uint8_t> block_input;
    try {
        block_input.reserve(kSha256Size + info_size + 1);
        while (written < output_size) {
            block_input.clear();
            if (previous_size != 0) {
                block_input.insert(block_input.end(), previous_block,
                                   previous_block + previous_size);
            }
            if (info_size != 0) {
                block_input.insert(block_input.end(), info, info + info_size);
            }
            block_input.push_back(counter);

            std::uint8_t next_block[kSha256Size]{};
            if (!hmac_sha256(pseudorandom_key, sizeof(pseudorandom_key),
                             block_input.data(), block_input.size(), next_block)) {
                clear_bytes(next_block, sizeof(next_block));
                throw 1;
            }
            std::memcpy(previous_block, next_block, sizeof(previous_block));
            previous_size = sizeof(previous_block);
            clear_bytes(next_block, sizeof(next_block));

            const std::size_t remaining = output_size - written;
            const std::size_t take = (std::min)(remaining, kSha256Size);
            std::memcpy(output + written, previous_block, take);
            written += take;
            ++counter;
        }
        success = true;
    } catch (...) {
        success = false;
    }

    clear_bytes(block_input.data(), block_input.size());
    clear_bytes(pseudorandom_key, sizeof(pseudorandom_key));
    clear_bytes(previous_block, sizeof(previous_block));
    clear_bytes(zero_salt, sizeof(zero_salt));
    if (!success) {
        clear_bytes(output, output_size);
    }
    return success;
}

} // namespace diagnostics::ipc::crypto
