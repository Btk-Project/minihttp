#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>
#include <array>
#include <span>
#include <bit>

namespace minihttp::detail {

inline auto sha1(std::span<const std::byte> input) -> std::array<std::byte, 20> {
    uint32_t h[5] = {0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0};
    
    std::vector<uint8_t> buf;
    buf.reserve(input.size() + 64);
    for (auto b : input) buf.push_back(static_cast<uint8_t>(b));
    
    buf.push_back(0x80);
    while ((buf.size() + 8) % 64 != 0) buf.push_back(0);
    
    uint64_t bits = input.size() * 8;
    for (int i = 56; i >= 0; i -= 8) buf.push_back((bits >> i) & 0xFF);

    for (size_t off = 0; off < buf.size(); off += 64) {
        uint32_t w[80], a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];

        for (int i = 0; i < 80; ++i) {
            if (i < 16) {
                w[i] = 0;
                for (int j = 0; j < 4; ++j) w[i] = (w[i] << 8) | buf[off + i * 4 + j];
            }
            else { 
                w[i] = std::rotl(w[i-3] ^ w[i-8] ^ w[i-14] ^ w[i-16], 1);
            }

            uint32_t f, k;
            if (i < 20)      { f = (b & c) | (~b & d);           k = 0x5A827999; }
            else if (i < 40) { f = b ^ c ^ d;                    k = 0x6ED9EBA1; }
            else if (i < 60) { f = (b & c) | (b & d) | (c & d);  k = 0x8F1BBCDC; }
            else             { f = b ^ c ^ d;                    k = 0xCA62C1D6; }

            uint32_t temp = std::rotl(a, 5) + f + e + k + w[i];
            e = d; d = c; c = std::rotl(b, 30); b = a; a = temp;
        }

        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
    }

    std::array<std::byte, 20> digest;
    for (int i = 0; i < 20; ++i) digest[i] = std::byte((h[i >> 2] >> ((3 - (i & 3)) * 8)) & 0xFF);
    return digest;
}

inline auto sha1(std::string_view content) -> std::array<std::byte, 20> {
    return sha1(std::as_bytes(std::span(content)));
}

} // namespace minihttp::detail