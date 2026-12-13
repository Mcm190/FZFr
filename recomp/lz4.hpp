#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

// Decode one independent raw LZ4 block, as used by compressed NSO segments.
// The input and output buffers must be distinct. No frame or dictionary support.
inline int LZ4_decompress_safe(const char* source, char* destination, int srcSize, int destSize) {
    if (!source || !destination || srcSize <= 0 || destSize < 0) return -1;
    auto src = reinterpret_cast<const std::uint8_t*>(source);
    const auto end = src + srcSize;
    auto dst = reinterpret_cast<std::uint8_t*>(destination);
    const auto limit = dst + destSize;
    auto readLength = [&](std::size_t& length) {
        if (length == 15) {
            std::uint8_t extra;
            do {
                if (src == end) return false;
                extra = *src++;
                length += extra;
            } while (extra == 255);
        }
        return length <= static_cast<std::size_t>(limit - dst);
    };
    while (src < end) {
        const auto token = *src++;
        std::size_t literals = token >> 4;
        if (!readLength(literals) || literals > static_cast<std::size_t>(end - src)) return -1;
        std::memcpy(dst, src, literals);
        dst += literals;
        src += literals;
        if (src == end) return destSize - static_cast<int>(limit - dst);
        if (end - src < 2) return -1;
        const auto distance = src[0] | (src[1] << 8);
        src += 2;
        if (!distance || distance > destSize - (limit - dst)) return -1;
        std::size_t match = token & 15;
        if (!readLength(match) || match + 4 > static_cast<std::size_t>(limit - dst)) return -1;
        // Overlapping matches can consume bytes emitted earlier in this same run.
        for (std::size_t i = 0; i < match + 4; ++i, ++dst) *dst = *(dst - distance);
    }
    return -1;
}
