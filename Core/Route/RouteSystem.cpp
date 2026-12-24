#include "RouteSystem.h"

#include <algorithm>
#include <chrono>
#include <cstring>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <iphlpapi.h>
#include <icmpapi.h>
#include <netioapi.h>
#include <tcpmib.h>
#include <tlhelp32.h>
#endif

namespace vx::route {

#ifdef _WIN32

namespace {

std::string wideToUtf8(const wchar_t *w)
{
    if (!w) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    if (n <= 1) return {};
    std::string s(static_cast<size_t>(n - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w, -1, s.data(), n, nullptr, nullptr);
    return s;
}

std::string sockaddrToV4(const SOCKADDR *sa)
{
    if (!sa || sa->sa_family != AF_INET) return {};
    char buf[INET_ADDRSTRLEN] = {};
    const auto *in = reinterpret_cast<const sockaddr_in *>(sa);
    if (!InetNtopA(AF_INET, const_cast<IN_ADDR *>(&in->sin_addr), buf, sizeof buf)) return {};
    return buf;
}

std::string lowerNoBraces(std::string s)
{
    s.erase(std::remove(s.begin(), s.end(), '{'), s.end());
    s.erase(std::remove(s.begin(), s.end(), '}'), s.end());
    for (auto &c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool looksVirtual(const std::string &desc, uint32_t ifType)
{
    std::string d = desc;
    for (auto &c : d) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    static const char *const words[] = {"virtual", "vpn", "tap-", "tunnel", "wireguard", "hyper-v", "vmware", "virtualbox",
                                        "loopback", "pseudo", "bluetooth", "wan miniport", "tailscale", "zerotier"};
    for (const char *w : words)
        if (d.find(w) != std::string::npos) return true;
    return ifType == IF_TYPE_TUNNEL || ifType == 53;
}

bool fillRow(const ManagedRoute &r, MIB_IPFORWARD_ROW2 &row, std::string &err)
{
    InitializeIpForwardEntry(&row);
    row.InterfaceLuid.Value = r.ifLuid;
    row.DestinationPrefix.Prefix.si_family = AF_INET;
    row.DestinationPrefix.PrefixLength = static_cast<UINT8>(r.prefixLen);
    if (InetPtonA(AF_INET, r.destination.c_str(), &row.DestinationPrefix.Prefix.Ipv4.sin_addr) != 1) { err = "Destino inválido."; return false; }
    row.NextHop.si_family = AF_INET;
    if (InetPtonA(AF_INET, r.nextHop.c_str(), &row.NextHop.Ipv4.sin_addr) != 1) { err = "Next-hop inválido."; return false; }
    NET_IFINDEX idx = 0;
    if (ConvertInterfaceLuidToIndex(&row.InterfaceLuid, &idx) != NO_ERROR) { err = "A interface já não existe."; return false; }
    row.InterfaceIndex = idx;
    return true;
}

} // namespace

bool systemAvailable() { return true; }

bool isElevated()
{
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return false;
    TOKEN_ELEVATION e{};
    DWORD len = 0;
    const bool ok = GetTokenInformation(token, TokenElevation, &e, sizeof e, &len) != 0 && e.TokenIsElevated != 0;
    CloseHandle(token);
    return ok;
}

uint64_t luidFromIndex(uint32_t ifIndex)
{
    NET_LUID luid{};
    if (ConvertInterfaceIndexToLuid(ifIndex, &luid) != NO_ERROR) return 0;
    return luid.Value;
}

std::vector<IfaceInfo> listInterfaces()
{
    std::vector<IfaceInfo> out;
    ULONG size = 32 * 1024;
    std::vector<unsigned char> buf;
    const ULONG flags = GAA_FLAG_INCLUDE_GATEWAYS | GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER;
    ULONG rc = ERROR_BUFFER_OVERFLOW;
    for (int attempt = 0; attempt < 3 && rc == ERROR_BUFFER_OVERFLOW; ++attempt) {
        buf.assign(size, 0);
        rc = GetAdaptersAddresses(AF_INET, flags, nullptr, reinterpret_cast<IP_ADAPTER_ADDRESSES *>(buf.data()), &size);
    }
    if (rc != NO_ERROR) return out;
    for (auto *a = reinterpret_cast<IP_ADAPTER_ADDRESSES *>(buf.data()); a; a = a->Next) {
        if (a->OperStatus != IfOperStatusUp || a->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;
        IfaceInfo i;
        i.luid = a->Luid.Value;
        i.index = a->IfIndex;
        i.guid = lowerNoBraces(a->AdapterName ? a->AdapterName : "");
        i.name = wideToUtf8(a->FriendlyName);
        i.description = wideToUtf8(a->Description);
        i.ifType = a->IfType;
        i.up = true;
        i.metric = a->Ipv4Metric;
        for (auto *u = a->FirstUnicastAddress; u && i.ipv4.empty(); u = u->Next) i.ipv4 = sockaddrToV4(u->Address.lpSockaddr);
        for (auto *g = a->FirstGatewayAddress; g && i.gateway.empty(); g = g->Next) i.gateway = sockaddrToV4(g->Address.lpSockaddr);
        i.looksVirtualOrVpn = looksVirtual(i.description + " " + i.name, a->IfType);
        if (!i.ipv4.empty()) out.push_back(i);
    }
    return out;
}

TraceResult traceRoute(const std::string &destIpv4, int maxHops, int tries, int timeoutMs,
                       const std::string &sourceIpv4, const std::atomic<bool> *cancel)
{
    TraceResult res;
    in_addr dst{}, src{};
    if (InetPtonA(AF_INET, destIpv4.c_str(), &dst) != 1) { res.error = "Destino IPv4 inválido."; return res; }
    if (!sourceIpv4.empty() && InetPtonA(AF_INET, sourceIpv4.c_str(), &src) != 1) { res.error = "Origem inválida."; return res; }
    maxHops = std::max(1, std::min(maxHops, 30));
    tries = std::max(1, std::min(tries, 3));
    timeoutMs = std::max(300, std::min(timeoutMs, 3000));
    HANDLE h = IcmpCreateFile();
    if (h == INVALID_HANDLE_VALUE) { res.error = "IcmpCreateFile falhou."; return res; }
    unsigned char payload[32];
    for (size_t k = 0; k < sizeof payload; ++k) payload[k] = static_cast<unsigned char>('a' + k % 23);
    std::vector<unsigned char> reply(sizeof(ICMP_ECHO_REPLY) + sizeof payload + 64);
    int silent = 0;
    for (int ttl = 1; ttl <= maxHops; ++ttl) {
        if (cancel && cancel->load()) { res.error = "Cancelado."; IcmpCloseHandle(h); return res; }
        Hop hop;
        hop.ttl = ttl;
        std::vector<double> rtts;
        for (int t = 0; t < tries; ++t) {
            if (cancel && cancel->load()) { res.error = "Cancelado."; IcmpCloseHandle(h); return res; }
            IP_OPTION_INFORMATION opts{};
            opts.Ttl = static_cast<UCHAR>(ttl);
            ++hop.tries;
            const auto t0 = std::chrono::steady_clock::now();
            const DWORD n = IcmpSendEcho2Ex(h, nullptr, nullptr, nullptr, src.S_un.S_addr, dst.S_un.S_addr, payload,
                                            static_cast<WORD>(sizeof payload), &opts, reply.data(),
                                            static_cast<DWORD>(reply.size()), static_cast<DWORD>(timeoutMs));
            const auto t1 = std::chrono::steady_clock::now();
            if (n == 0) continue; // timeout/erro: sem resposta neste salto
            const auto *er = reinterpret_cast<const ICMP_ECHO_REPLY *>(reply.data());
            if (er->Status == IP_SUCCESS || er->Status == IP_TTL_EXPIRED_TRANSIT) {
                ++hop.replies;
                rtts.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
                char buf[INET_ADDRSTRLEN] = {};
                IN_ADDR from{};
                from.S_un.S_addr = er->Address;
                if (InetNtopA(AF_INET, &from, buf, sizeof buf)) hop.address = buf;
                if (er->Status == IP_SUCCESS) hop.reachedDestination = true;
            }
        }
        if (!rtts.empty()) {
            std::sort(rtts.begin(), rtts.end());
            hop.minMs = rtts.front();
            hop.medianMs = rtts[rtts.size() / 2];
            silent = 0;
        } else {
            ++silent;
        }
        res.hops.push_back(hop);
        if (hop.reachedDestination) { res.destinationReached = true; break; }
        if (silent >= 6) break; // 6 saltos seguidos mudos: parar em vez de insistir
    }
    IcmpCloseHandle(h);
    res.ok = true;
    return res;
}

bool createHostRoute(const ManagedRoute &r, std::string &err)
{
    if (!validateManagedRoute(r, err)) return false;
    if (!isElevated()) { err = "São necessárias permissões de administrador para alterar rotas."; return false; }
    MIB_IPFORWARD_ROW2 row;
    if (!fillRow(r, row, err)) return false;
    row.Metric = r.metric;
    row.Protocol = static_cast<NL_ROUTE_PROTOCOL>(3); // MIB_IPPROTO_NETMGMT
    row.Origin = NlroManual;
    row.ValidLifetime = 0xffffffff;
    row.PreferredLifetime = 0xffffffff;
    row.Publish = FALSE;
    row.Immortal = FALSE;
    if (hostRouteExists(r)) { err = "A rota já existe na tabela (não criada pelo VYTRIX nesta operação)."; return false; }
    const DWORD rc = CreateIpForwardEntry2(&row);
    if (rc != NO_ERROR) { err = "CreateIpForwardEntry2 falhou (código " + std::to_string(rc) + ")."; return false; }
    if (!hostRouteExists(r)) { err = "A rota não foi confirmada na tabela depois de criada."; DeleteIpForwardEntry2(&row); return false; }
    return true; // rota ativa (não persistente): desaparece no reinício do Windows
}

bool deleteHostRoute(const ManagedRoute &r, std::string &err)
{
    std::string verr;
    if (!validateManagedRoute(r, verr)) { err = verr; return false; }
    if (!isElevated()) { err = "São necessárias permissões de administrador para alterar rotas."; return false; }
    if (!hostRouteExists(r)) return true; // já não existe: nada a remover
    MIB_IPFORWARD_ROW2 row;
    if (!fillRow(r, row, err)) return false;
    const DWORD rc = DeleteIpForwardEntry2(&row);
    if (rc != NO_ERROR && rc != ERROR_NOT_FOUND) { err = "DeleteIpForwardEntry2 falhou (código " + std::to_string(rc) + ")."; return false; }
    if (hostRouteExists(r)) { err = "A rota continua na tabela depois de removida."; return false; }
    return true;
}

bool hostRouteExists(const ManagedRoute &r)
{
    MIB_IPFORWARD_ROW2 row;
    std::string err;
    if (!fillRow(r, row, err)) return false;
    // GetIpForwardEntry2 usa a chave (LUID/índice, prefixo, next-hop); depois confirma-se o next-hop lido.
    if (GetIpForwardEntry2(&row) != NO_ERROR) return false;
    char buf[INET_ADDRSTRLEN] = {};
    if (!InetNtopA(AF_INET, &row.NextHop.Ipv4.sin_addr, buf, sizeof buf)) return false;
    return r.nextHop == buf && row.DestinationPrefix.PrefixLength == r.prefixLen;
}


std::vector<ProcInfo> findProcesses(const std::vector<std::string> &exeNames)
{
    std::vector<ProcInfo> out;
    auto lower = [](std::string s) { for (auto &ch : s) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch))); return s; };
    std::vector<std::string> wanted;
    for (const auto &n : exeNames) wanted.push_back(lower(n));
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return out;
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof pe;
    if (Process32FirstW(snap, &pe)) {
        do {
            const std::string name = lower(wideToUtf8(pe.szExeFile));
            if (std::find(wanted.begin(), wanted.end(), name) == wanted.end()) continue;
            ProcInfo p;
            p.pid = pe.th32ProcessID;
            p.exeName = wideToUtf8(pe.szExeFile);
            HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, p.pid);
            if (h) {
                FILETIME c{}, e{}, k{}, u{};
                if (GetProcessTimes(h, &c, &e, &k, &u))
                    p.creationTime = (static_cast<uint64_t>(c.dwHighDateTime) << 32) | c.dwLowDateTime;
                wchar_t buf[MAX_PATH * 2] = {};
                DWORD len = static_cast<DWORD>(sizeof buf / sizeof buf[0]);
                if (QueryFullProcessImageNameW(h, 0, buf, &len)) p.path = wideToUtf8(buf);
                CloseHandle(h);
            }
            out.push_back(p);
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return out;
}

bool sameProcessAlive(uint32_t pid, uint64_t creationTime)
{
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) return false;
    FILETIME c{}, e{}, k{}, u{};
    const bool ok = GetProcessTimes(h, &c, &e, &k, &u) != 0;
    DWORD code = 0;
    const bool running = GetExitCodeProcess(h, &code) != 0 && code == STILL_ACTIVE;
    CloseHandle(h);
    if (!ok || !running) return false;
    const uint64_t created = (static_cast<uint64_t>(c.dwHighDateTime) << 32) | c.dwLowDateTime;
    return created == creationTime;
}

std::vector<TcpEndpoint> tcpEndpointsForPid(uint32_t pid)
{
    std::vector<TcpEndpoint> out;
    ULONG size = 0;
    if (GetExtendedTcpTable(nullptr, &size, FALSE, AF_INET, TCP_TABLE_OWNER_PID_ALL, 0) != ERROR_INSUFFICIENT_BUFFER) return out;
    std::vector<unsigned char> buf(size + 4096);
    size = static_cast<ULONG>(buf.size());
    if (GetExtendedTcpTable(buf.data(), &size, FALSE, AF_INET, TCP_TABLE_OWNER_PID_ALL, 0) != NO_ERROR) return out;
    const auto *table = reinterpret_cast<const MIB_TCPTABLE_OWNER_PID *>(buf.data());
    for (DWORD i = 0; i < table->dwNumEntries; ++i) {
        const auto &row = table->table[i];
        if (row.dwOwningPid != pid || row.dwState != MIB_TCP_STATE_ESTAB) continue;
        IN_ADDR a{};
        a.S_un.S_addr = row.dwRemoteAddr;
        char ip[INET_ADDRSTRLEN] = {};
        if (!InetNtopA(AF_INET, &a, ip, sizeof ip)) continue;
        if (!isPublicIPv4(ip)) continue;
        TcpEndpoint t;
        t.remoteIp = ip;
        t.remotePort = ntohs(static_cast<u_short>(row.dwRemotePort));
        bool dup = false;
        for (const auto &x : out) if (x.remoteIp == t.remoteIp && x.remotePort == t.remotePort) dup = true;
        if (!dup) out.push_back(t);
        if (out.size() >= 32) break;
    }
    return out;
}

bool interfaceOctets(uint64_t luid, uint64_t &inOctets, uint64_t &outOctets)
{
    MIB_IF_ROW2 row{};
    row.InterfaceLuid.Value = luid;
    if (GetIfEntry2(&row) != NO_ERROR) return false;
    inOctets = row.InOctets;
    outOctets = row.OutOctets;
    return true;
}

#else // ---------------------------------------------------------------- fora do Windows

bool systemAvailable() { return false; }
bool isElevated() { return false; }
std::vector<IfaceInfo> listInterfaces() { return {}; }
uint64_t luidFromIndex(uint32_t) { return 0; }
TraceResult traceRoute(const std::string &, int, int, int, const std::string &, const std::atomic<bool> *)
{
    TraceResult r; r.error = "Traceroute só está disponível no Windows."; return r;
}
bool createHostRoute(const ManagedRoute &, std::string &err) { err = "Rotas só estão disponíveis no Windows."; return false; }
bool deleteHostRoute(const ManagedRoute &, std::string &err) { err = "Rotas só estão disponíveis no Windows."; return false; }
bool hostRouteExists(const ManagedRoute &) { return false; }
std::vector<ProcInfo> findProcesses(const std::vector<std::string> &) { return {}; }
bool sameProcessAlive(uint32_t, uint64_t) { return false; }
std::vector<TcpEndpoint> tcpEndpointsForPid(uint32_t) { return {}; }
bool interfaceOctets(uint64_t, uint64_t &, uint64_t &) { return false; }

#endif

} // namespace vx::route
