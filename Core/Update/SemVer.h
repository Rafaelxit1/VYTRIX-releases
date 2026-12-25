#pragma once
// Versionamento semântico 2.0.0 (comparação numérica, nunca textual).
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace vytrix::update {

struct SemVer
{
    std::uint64_t major = 0, minor = 0, patch = 0;
    std::vector<std::string> pre;   // identificadores de pré-lançamento (vazio = estável)

    bool isPrerelease() const { return !pre.empty(); }
};

namespace detail {
inline bool allDigits(const std::string &s)
{
    if (s.empty()) return false;
    for (char c : s) if (c < '0' || c > '9') return false;
    return true;
}
inline bool parseNumber(const std::string &s, std::uint64_t *out)
{
    if (!allDigits(s) || s.size() > 9) return false;       // limite evita overflow
    if (s.size() > 1 && s[0] == '0') return false;         // sem zeros à esquerda
    *out = std::stoull(s);
    return true;
}
inline std::vector<std::string> split(const std::string &s, char sep)
{
    std::vector<std::string> parts;
    std::string cur;
    for (char c : s) { if (c == sep) { parts.push_back(cur); cur.clear(); } else cur += c; }
    parts.push_back(cur);
    return parts;
}
} // namespace detail

// Aceita "1.2.3", "v1.2.3", "1.2.3-beta.1", "1.2.3+build" (build ignorado).
inline bool parseSemVer(std::string text, SemVer *out)
{
    if (text.size() > 64) return false;
    if (!text.empty() && (text[0] == 'v' || text[0] == 'V')) text.erase(0, 1);
    const auto plus = text.find('+');
    if (plus != std::string::npos) {
        const std::string build = text.substr(plus + 1);
        if (build.empty()) return false;
        text.erase(plus);
    }
    std::string pre;
    const auto dash = text.find('-');
    if (dash != std::string::npos) { pre = text.substr(dash + 1); text.erase(dash); if (pre.empty()) return false; }

    const auto nums = detail::split(text, '.');
    if (nums.size() != 3) return false;
    SemVer v;
    if (!detail::parseNumber(nums[0], &v.major) || !detail::parseNumber(nums[1], &v.minor) ||
        !detail::parseNumber(nums[2], &v.patch)) return false;
    if (!pre.empty()) {
        for (const auto &id : detail::split(pre, '.')) {
            if (id.empty()) return false;
            for (char c : id) {
                const bool ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') ||
                                (c >= 'A' && c <= 'Z') || c == '-';
                if (!ok) return false;
            }
            if (detail::allDigits(id) && id.size() > 1 && id[0] == '0') return false;
            v.pre.push_back(id);
        }
    }
    if (out) *out = v;
    return true;
}

// <0, 0, >0
inline int compareSemVer(const SemVer &a, const SemVer &b)
{
    if (a.major != b.major) return a.major < b.major ? -1 : 1;
    if (a.minor != b.minor) return a.minor < b.minor ? -1 : 1;
    if (a.patch != b.patch) return a.patch < b.patch ? -1 : 1;
    if (a.pre.empty() && b.pre.empty()) return 0;
    if (a.pre.empty()) return 1;     // estável > pré-lançamento
    if (b.pre.empty()) return -1;
    const std::size_t n = std::min(a.pre.size(), b.pre.size());
    for (std::size_t i = 0; i < n; ++i) {
        const bool an = detail::allDigits(a.pre[i]), bn = detail::allDigits(b.pre[i]);
        if (an && bn) {
            const auto x = std::stoull(a.pre[i]), y = std::stoull(b.pre[i]);
            if (x != y) return x < y ? -1 : 1;
        } else if (an != bn) {
            return an ? -1 : 1;      // numérico < alfanumérico
        } else if (a.pre[i] != b.pre[i]) {
            return a.pre[i] < b.pre[i] ? -1 : 1;
        }
    }
    if (a.pre.size() == b.pre.size()) return 0;
    return a.pre.size() < b.pre.size() ? -1 : 1;
}

} // namespace vytrix::update
