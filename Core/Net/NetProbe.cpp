#include "NetProbe.h"

#include <chrono>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>

#ifdef _WIN32
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <winsock2.h>
#  include <ws2tcpip.h>
#  include <iphlpapi.h>
#  include <icmpapi.h>
#  include <netioapi.h>
#else
#  include <arpa/inet.h>
#  include <netdb.h>
#  include <sys/socket.h>
#endif

namespace vx::net {

bool resolveHost(const std::string &host, std::vector<std::string> &ips, std::string &err)
{
    ips.clear();
    if (host.empty() || host.size() > 253) { err = "destino vazio ou demasiado longo"; return false; }
    for (unsigned char c : host)
        if (!(std::isalnum(c) || c == '.' || c == '-' || c == '_' || c == ':')) { err = "o destino tem caracteres inválidos"; return false; }
#ifdef _WIN32
    static bool net = [] { WSADATA d; return WSAStartup(MAKEWORD(2, 2), &d) == 0; }();
    if (!net) { err = "Winsock indisponível"; return false; }
#endif
    addrinfo hints{}, *res = nullptr;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host.c_str(), nullptr, &hints, &res) != 0 || !res) { err = "não foi possível resolver '" + host + "'"; return false; }
    std::vector<std::string> v4, v6;
    for (addrinfo *p = res; p; p = p->ai_next) {
        char buf[64] = {};
        if (p->ai_family == AF_INET) {
            inet_ntop(AF_INET, &reinterpret_cast<sockaddr_in *>(p->ai_addr)->sin_addr, buf, sizeof buf);
            std::string s(buf); if (std::find(v4.begin(), v4.end(), s) == v4.end()) v4.push_back(s);
        } else if (p->ai_family == AF_INET6) {
            inet_ntop(AF_INET6, &reinterpret_cast<sockaddr_in6 *>(p->ai_addr)->sin6_addr, buf, sizeof buf);
            std::string s(buf); if (std::find(v6.begin(), v6.end(), s) == v6.end()) v6.push_back(s);
        }
    }
    freeaddrinfo(res);
    ips = v4; ips.insert(ips.end(), v6.begin(), v6.end());
    if (ips.empty()) { err = "sem endereços IP para '" + host + "'"; return false; }
    return true;
}

#ifdef _WIN32

ProbeResult icmpPing(const std::string &ip, int timeoutMs, const std::string &sourceIp)
{
    ProbeResult r;
    static bool net = [] { WSADATA d; return WSAStartup(MAKEWORD(2, 2), &d) == 0; }();
    if (!net) { r.status = "error"; r.detail = "Winsock indisponível"; return r; }
    if (timeoutMs < 100) timeoutMs = 100;
    if (timeoutMs > 10000) timeoutMs = 10000;
    unsigned char payload[32];
    for (size_t i = 0; i < sizeof payload; ++i) payload[i] = static_cast<unsigned char>('a' + i % 23);
    IP_OPTION_INFORMATION opts{};
    opts.Ttl = 128;

    in_addr d4{};
    if (InetPtonA(AF_INET, ip.c_str(), &d4) == 1) {
        HANDLE h = IcmpCreateFile();
        if (h == INVALID_HANDLE_VALUE) { r.status = "error"; r.detail = "IcmpCreateFile falhou"; return r; }
        in_addr s4{};
        if (!sourceIp.empty() && InetPtonA(AF_INET, sourceIp.c_str(), &s4) != 1) { IcmpCloseHandle(h); r.status = "error"; r.detail = "origem inválida"; return r; }
        std::vector<unsigned char> reply(sizeof(ICMP_ECHO_REPLY) + sizeof payload + 64);
        const auto t0 = std::chrono::steady_clock::now();
        const DWORD n = IcmpSendEcho2Ex(h, nullptr, nullptr, nullptr, s4.S_un.S_addr, d4.S_un.S_addr, payload,
                                        static_cast<WORD>(sizeof payload), &opts, reply.data(),
                                        static_cast<DWORD>(reply.size()), static_cast<DWORD>(timeoutMs));
        const auto t1 = std::chrono::steady_clock::now();
        const DWORD err = n == 0 ? GetLastError() : 0;
        IcmpCloseHandle(h);
        if (n == 0) {
            if (err == IP_REQ_TIMED_OUT) r.status = "timeout";
            else { r.status = "error"; r.detail = "erro ICMP " + std::to_string(err); }
            return r;
        }
        const auto *er = reinterpret_cast<const ICMP_ECHO_REPLY *>(reply.data());
        if (er->Status == IP_SUCCESS) {
            r.replied = true; r.status = "ok";
            r.rttMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
        } else { r.status = "unreachable"; r.detail = "estado ICMP " + std::to_string(er->Status); }
        return r;
    }

    in6_addr d6{};
    if (InetPtonA(AF_INET6, ip.c_str(), &d6) == 1) {
        HANDLE h = Icmp6CreateFile();
        if (h == INVALID_HANDLE_VALUE) { r.status = "error"; r.detail = "Icmp6CreateFile falhou"; return r; }
        sockaddr_in6 src{}, dst{};
        src.sin6_family = AF_INET6;
        if (!sourceIp.empty() && InetPtonA(AF_INET6, sourceIp.c_str(), &src.sin6_addr) != 1) { IcmpCloseHandle(h); r.status = "error"; r.detail = "origem inválida"; return r; }
        dst.sin6_family = AF_INET6; dst.sin6_addr = d6;
        std::vector<unsigned char> reply(sizeof(ICMPV6_ECHO_REPLY) + sizeof payload + 64);
        const auto t0 = std::chrono::steady_clock::now();
        const DWORD n = Icmp6SendEcho2(h, nullptr, nullptr, nullptr, &src, &dst, payload, static_cast<WORD>(sizeof payload),
                                       &opts, reply.data(), static_cast<DWORD>(reply.size()), static_cast<DWORD>(timeoutMs));
        const auto t1 = std::chrono::steady_clock::now();
        const DWORD err = n == 0 ? GetLastError() : 0;
        IcmpCloseHandle(h);
        if (n == 0) {
            if (err == IP_REQ_TIMED_OUT) r.status = "timeout";
            else { r.status = "error"; r.detail = "erro ICMPv6 " + std::to_string(err); }
            return r;
        }
        const auto *er = reinterpret_cast<const ICMPV6_ECHO_REPLY *>(reply.data());
        if (er->Status == IP_SUCCESS) {
            r.replied = true; r.status = "ok";
            r.rttMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
        } else { r.status = "unreachable"; r.detail = "estado ICMPv6 " + std::to_string(er->Status); }
        return r;
    }
    r.status = "error"; r.detail = "endereço IP inválido";
    return r;
}

namespace {
std::string sockaddrToString(const SOCKADDR_INET &a)
{
    char buf[64] = {};
    if (a.si_family == AF_INET) InetNtopA(AF_INET, &a.Ipv4.sin_addr, buf, sizeof buf);
    else if (a.si_family == AF_INET6) InetNtopA(AF_INET6, &a.Ipv6.sin6_addr, buf, sizeof buf);
    return buf;
}
bool isUnspecified(const std::string &s) { return s.empty() || s == "0.0.0.0" || s == "::"; }
}

RouteInfo bestRoute(const std::string &destIp)
{
    RouteInfo r;
    SOCKADDR_INET dest{};
    if (InetPtonA(AF_INET, destIp.c_str(), &dest.Ipv4.sin_addr) == 1) dest.si_family = AF_INET;
    else if (InetPtonA(AF_INET6, destIp.c_str(), &dest.Ipv6.sin6_addr) == 1) dest.si_family = AF_INET6;
    else { r.error = "endereço de destino inválido"; return r; }
    MIB_IPFORWARD_ROW2 row{};
    SOCKADDR_INET src{};
    const DWORD rc = GetBestRoute2(nullptr, 0, nullptr, &dest, 0, &row, &src);
    if (rc != NO_ERROR) { r.error = "GetBestRoute2 falhou (erro " + std::to_string(rc) + "): sem rota local para o destino"; return r; }
    r.ok = true;
    r.ifIndex = row.InterfaceIndex;
    r.metric = row.Metric;
    r.nextHop = sockaddrToString(row.NextHop);
    if (isUnspecified(r.nextHop)) r.nextHop.clear();
    r.sourceAddress = sockaddrToString(src);
    GUID g{};
    if (ConvertInterfaceLuidToGuid(&row.InterfaceLuid, &g) == NO_ERROR) {
        char buf[48];
        std::snprintf(buf, sizeof buf, "%08lX-%04hX-%04hX-%02hhX%02hhX-%02hhX%02hhX%02hhX%02hhX%02hhX%02hhX", g.Data1, g.Data2, g.Data3,
                      g.Data4[0], g.Data4[1], g.Data4[2], g.Data4[3], g.Data4[4], g.Data4[5], g.Data4[6], g.Data4[7]);
        r.ifGuid = buf;
    }
    return r;
}

int routeTableSize()
{
    PMIB_IPFORWARD_TABLE2 t = nullptr;
    if (GetIpForwardTable2(AF_UNSPEC, &t) != NO_ERROR || !t) return -1;
    const int n = static_cast<int>(t->NumEntries);
    FreeMibTable(t);
    return n;
}

#else  // fora do Windows: indisponível

ProbeResult icmpPing(const std::string &, int, const std::string &)
{
    ProbeResult r; r.status = "error"; r.detail = "ICMP nativo só está disponível no Windows"; return r;
}
RouteInfo bestRoute(const std::string &) { RouteInfo r; r.error = "consulta de rotas só está disponível no Windows"; return r; }
int routeTableSize() { return -1; }

#endif

} // namespace vx::net
