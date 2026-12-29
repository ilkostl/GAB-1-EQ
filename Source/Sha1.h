#pragma once
// SHA-1, only as a name for a sample: the same sound has the same name here, in the web app and in preset files.
#include <cstdint>
#include <cstring>
#include <string>

namespace gab
{
class Sha1
{
public:
    void add (const void* data, size_t n)
    {
        const auto* p = static_cast<const uint8_t*> (data);
        total += n;
        if (fill > 0) { const size_t k = n < 64 - fill ? n : 64 - fill; std::memcpy (rest + fill, p, k); fill += k; p += k; n -= k; if (fill < 64) return; block (rest); fill = 0; }
        for (; n >= 64; p += 64, n -= 64) block (p);
        if (n > 0) { std::memcpy (rest, p, n); fill = n; }
    }
    std::string hex()
    {
        const uint64_t bits = total * 8;
        const uint8_t one = 0x80, none = 0; uint8_t len[8];
        add (&one, 1); while (fill != 56) add (&none, 1);
        for (int i = 0; i < 8; ++i) len[i] = (uint8_t) (bits >> (56 - 8 * i));
        add (len, 8);
        std::string o; for (const auto x : h) for (int i = 28; i >= 0; i -= 4) o += "0123456789abcdef"[(x >> i) & 15];
        return o;
    }

private:
    uint32_t h[5] { 0x67452301u, 0xEFCDAB89u, 0x98BADCFEu, 0x10325476u, 0xC3D2E1F0u };
    uint8_t rest[64] {}; size_t fill = 0; uint64_t total = 0;
    static uint32_t rol (uint32_t x, int n) { return x << n | x >> (32 - n); }
    void block (const uint8_t* p)
    {
        uint32_t w[80], a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
        for (int i = 0; i < 16; ++i) w[i] = (uint32_t) p[i * 4] << 24 | (uint32_t) p[i * 4 + 1] << 16 | (uint32_t) p[i * 4 + 2] << 8 | p[i * 4 + 3];
        for (int i = 16; i < 80; ++i) w[i] = rol (w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        for (int i = 0; i < 80; ++i)
        {
            const uint32_t f = i < 20 ? (b & c) | (~b & d) : i < 40 ? b ^ c ^ d : i < 60 ? (b & c) | (b & d) | (c & d) : b ^ c ^ d, k = i < 20 ? 0x5A827999u : i < 40 ? 0x6ED9EBA1u : i < 60 ? 0x8F1BBCDCu : 0xCA62C1D6u;
            const uint32_t t = rol (a, 5) + f + e + k + w[i]; e = d; d = c; c = rol (b, 30); b = a; a = t;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
    }
};
} // namespace gab
