#pragma once
// SHA-256 independente de Qt/Windows (partilhado entre a aplicação e o VYTRIXUpdater.exe).
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>

namespace vytrix::update {

class Sha256
{
public:
    Sha256() { reset(); }

    void reset()
    {
        m_state = {0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
                   0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u};
        m_bits = 0;
        m_used = 0;
    }

    void update(const void *data, std::size_t size)
    {
        const auto *p = static_cast<const std::uint8_t *>(data);
        m_bits += static_cast<std::uint64_t>(size) * 8u;
        while (size > 0) {
            const std::size_t take = std::min<std::size_t>(64 - m_used, size);
            std::memcpy(m_buffer.data() + m_used, p, take);
            m_used += take; p += take; size -= take;
            if (m_used == 64) { block(m_buffer.data()); m_used = 0; }
        }
    }

    std::array<std::uint8_t, 32> finish()
    {
        const std::uint64_t bits = m_bits;
        const std::uint8_t pad = 0x80;
        update(&pad, 1);
        const std::uint8_t zero = 0;
        while (m_used != 56) update(&zero, 1);
        std::uint8_t len[8];
        for (int i = 0; i < 8; ++i) len[i] = static_cast<std::uint8_t>(bits >> (56 - 8 * i));
        update(len, 8);
        std::array<std::uint8_t, 32> out{};
        for (int i = 0; i < 8; ++i)
            for (int j = 0; j < 4; ++j)
                out[i * 4 + j] = static_cast<std::uint8_t>(m_state[i] >> (24 - 8 * j));
        return out;
    }

    std::string finishHex()
    {
        static const char *digits = "0123456789abcdef";
        const auto d = finish();
        std::string s;
        for (auto b : d) { s += digits[b >> 4]; s += digits[b & 15]; }
        return s;
    }

    static std::string hex(const void *data, std::size_t size)
    {
        Sha256 h; h.update(data, size); return h.finishHex();
    }

private:
    static std::uint32_t rotr(std::uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }

    void block(const std::uint8_t *c)
    {
        static const std::uint32_t k[64] = {
            0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
            0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
            0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
            0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
            0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
            0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
            0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
            0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
        std::uint32_t w[64];
        for (int i = 0; i < 16; ++i)
            w[i] = (std::uint32_t(c[i*4]) << 24) | (std::uint32_t(c[i*4+1]) << 16) |
                   (std::uint32_t(c[i*4+2]) << 8) | std::uint32_t(c[i*4+3]);
        for (int i = 16; i < 64; ++i) {
            const std::uint32_t s0 = rotr(w[i-15],7) ^ rotr(w[i-15],18) ^ (w[i-15] >> 3);
            const std::uint32_t s1 = rotr(w[i-2],17) ^ rotr(w[i-2],19) ^ (w[i-2] >> 10);
            w[i] = w[i-16] + s0 + w[i-7] + s1;
        }
        auto s = m_state;
        for (int i = 0; i < 64; ++i) {
            const std::uint32_t S1 = rotr(s[4],6) ^ rotr(s[4],11) ^ rotr(s[4],25);
            const std::uint32_t ch = (s[4] & s[5]) ^ (~s[4] & s[6]);
            const std::uint32_t t1 = s[7] + S1 + ch + k[i] + w[i];
            const std::uint32_t S0 = rotr(s[0],2) ^ rotr(s[0],13) ^ rotr(s[0],22);
            const std::uint32_t mj = (s[0] & s[1]) ^ (s[0] & s[2]) ^ (s[1] & s[2]);
            const std::uint32_t t2 = S0 + mj;
            s[7]=s[6]; s[6]=s[5]; s[5]=s[4]; s[4]=s[3]+t1; s[3]=s[2]; s[2]=s[1]; s[1]=s[0]; s[0]=t1+t2;
        }
        for (int i = 0; i < 8; ++i) m_state[i] += s[i];
    }

    std::array<std::uint32_t, 8> m_state{};
    std::array<std::uint8_t, 64> m_buffer{};
    std::uint64_t m_bits = 0;
    std::size_t m_used = 0;
};

} // namespace vytrix::update
