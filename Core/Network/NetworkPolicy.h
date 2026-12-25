#pragma once

#include <array>
#include <string_view>

namespace vytrix::network {

struct DnsPreset {
    std::string_view id;
    std::string_view name;
    std::string_view ipv4Primary;
    std::string_view ipv4Secondary;
    std::string_view dohTemplate;
    std::string_view note;
};

// Lista fechada de fornecedores: os templates DoH são específicos do IP do servidor.
inline constexpr std::array<DnsPreset, 3> kDnsPresets{{
    {"cloudflare", "Cloudflare", "1.1.1.1", "1.0.0.1",
     "https://cloudflare-dns.com/dns-query", "DNS público da Cloudflare."},
    {"google", "Google Public DNS", "8.8.8.8", "8.8.4.4",
     "https://dns.google/dns-query", "DNS público da Google."},
    {"quad9", "Quad9", "9.9.9.9", "149.112.112.112",
     "https://dns.quad9.net/dns-query", "DNS público da Quad9 com bloqueio de domínios maliciosos."}
}};

inline constexpr const DnsPreset *findDnsPreset(std::string_view id)
{
    for (const auto &preset : kDnsPresets)
        if (preset.id == id) return &preset;
    return nullptr;
}

inline constexpr std::array<std::string_view, 6> kManagedTcpSettings{{
    "Automatic", "Internet", "InternetCustom", "Datacenter", "DatacenterCustom", "Compat"
}};

inline constexpr bool isManagedTcpSetting(std::string_view id)
{
    for (const auto setting : kManagedTcpSettings)
        if (setting == id) return true;
    return false;
}

inline constexpr bool isHexGuid(std::string_view value)
{
    if (value.size() != 36) return false;
    for (std::size_t i = 0; i < value.size(); ++i) {
        if (i == 8 || i == 13 || i == 18 || i == 23) {
            if (value[i] != '-') return false;
            continue;
        }
        const char c = value[i];
        const bool digit = c >= '0' && c <= '9';
        const bool lower = c >= 'a' && c <= 'f';
        const bool upper = c >= 'A' && c <= 'F';
        if (!digit && !lower && !upper) return false;
    }
    return true;
}

inline constexpr bool isSafeResolverId(std::string_view id)
{
    return id == "cloudflare" || id == "google" || id == "quad9";
}

} // namespace vytrix::network
