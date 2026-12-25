#pragma once
// Classificação de adaptadores por descrição/tipo (VPN, virtual). Heurística — mostrada como "provável".
#include <algorithm>
#include <cctype>
#include <string>

namespace vx::net {

inline std::string lowerAscii(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

inline bool containsAny(const std::string &hay, std::initializer_list<const char *> needles)
{
    for (const char *n : needles) if (hay.find(n) != std::string::npos) return true;
    return false;
}

inline bool looksVpn(const std::string &description)
{
    const std::string d = lowerAscii(description);
    return containsAny(d, {"vpn", "wireguard", "openvpn", "tap-windows", "tap-nordvpn", "nordlynx", "wintun", "anyconnect",
                           "fortinet", "globalprotect", "proton", "mullvad", "expressvpn", "cloudflare warp", "tailscale",
                           "zerotier", "pptp", "l2tp", "sstp"});
}

inline bool looksVirtual(const std::string &description)
{
    const std::string d = lowerAscii(description);
    return containsAny(d, {"hyper-v", "vethernet", "virtual", "vmware", "virtualbox", "vbox", "wsl", "loopback",
                           "npcap", "bluetooth", "miniport", "teredo", "isatap", "6to4", "docker"});
}

} // namespace vx::net
