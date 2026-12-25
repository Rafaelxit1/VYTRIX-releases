#pragma once
// Validação estrita de endereços IP (sem depender do sistema). Usado antes de qualquer
// consulta DNS ou alteração de configuração: nenhum texto livre chega às APIs do Windows.
#include <array>
#include <cstdint>
#include <optional>
#include <string>

namespace vx::net {

enum class IpFamily { V4, V6 };

inline bool parseIPv4(const std::string &s, std::array<uint8_t, 4> *out = nullptr)
{
    std::array<uint8_t, 4> v{};
    size_t i = 0;
    for (int part = 0; part < 4; ++part) {
        if (i >= s.size() || s[i] < '0' || s[i] > '9') return false;
        size_t start = i;
        unsigned n = 0;
        while (i < s.size() && s[i] >= '0' && s[i] <= '9') { n = n * 10 + (s[i] - '0'); ++i; if (i - start > 3) return false; }
        if (i - start > 1 && s[start] == '0') return false;   // sem zeros à esquerda (ambíguo)
        if (n > 255) return false;
        v[part] = static_cast<uint8_t>(n);
        if (part < 3) { if (i >= s.size() || s[i] != '.') return false; ++i; }
    }
    if (i != s.size()) return false;
    if (out) *out = v;
    return true;
}

inline bool parseIPv6(const std::string &s, std::array<uint8_t, 16> *out = nullptr)
{
    if (s.empty() || s.size() > 45) return false;
    std::array<uint16_t, 8> groups{};
    int count = 0, gap = -1;      // gap = posição onde está o "::"
    size_t i = 0;
    if (s.compare(0, 2, "::") == 0) { gap = 0; i = 2; if (i == s.size()) { if (out) out->fill(0); return true; } }
    else if (s[0] == ':') return false;
    while (i < s.size()) {
        // IPv4 embutido no fim (ex.: ::ffff:1.2.3.4)
        size_t dot = s.find('.', i);
        size_t colon = s.find(':', i);
        if (dot != std::string::npos && (colon == std::string::npos || dot < colon)) {
            std::array<uint8_t, 4> v4{};
            if (!parseIPv4(s.substr(i), &v4) || count > 6) return false;
            groups[count++] = static_cast<uint16_t>(v4[0] << 8 | v4[1]);
            groups[count++] = static_cast<uint16_t>(v4[2] << 8 | v4[3]);
            i = s.size();
            break;
        }
        size_t start = i;
        unsigned n = 0;
        while (i < s.size() && s[i] != ':') {
            char c = s[i]; unsigned d;
            if (c >= '0' && c <= '9') d = c - '0';
            else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
            else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
            else return false;
            n = n * 16 + d; ++i;
            if (i - start > 4) return false;
        }
        if (i == start) return false;
        if (count >= 8) return false;
        groups[count++] = static_cast<uint16_t>(n);
        if (i == s.size()) break;
        ++i;                                   // salta ':'
        if (i < s.size() && s[i] == ':') {     // "::"
            if (gap >= 0) return false;
            gap = count; ++i;
            if (i == s.size()) break;
        } else if (i == s.size()) return false; // termina num ':' solto
    }
    std::array<uint16_t, 8> full{};
    if (gap < 0) { if (count != 8) return false; full = groups; }
    else {
        if (count > 7) return false;
        int tail = count - gap;
        for (int k = 0; k < gap; ++k) full[k] = groups[k];
        for (int k = 0; k < tail; ++k) full[8 - tail + k] = groups[gap + k];
    }
    if (out) for (int k = 0; k < 8; ++k) { (*out)[2*k] = full[k] >> 8; (*out)[2*k+1] = full[k] & 0xff; }
    return true;
}

inline std::optional<IpFamily> classifyIp(const std::string &s)
{
    if (parseIPv4(s)) return IpFamily::V4;
    if (s.find(':') != std::string::npos && parseIPv6(s)) return IpFamily::V6;
    return std::nullopt;
}

// IPv4 privado / local (para ocultar na exportação).
inline bool isPrivateV4(const std::string &s)
{
    std::array<uint8_t, 4> a{};
    if (!parseIPv4(s, &a)) return false;
    return a[0] == 10 || (a[0] == 172 && a[1] >= 16 && a[1] <= 31) || (a[0] == 192 && a[1] == 168)
        || (a[0] == 169 && a[1] == 254) || a[0] == 127;
}

} // namespace vx::net
