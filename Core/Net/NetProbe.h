#pragma once
// Sondas de rede nativas (ICMP e rotas locais). Windows: IcmpSendEcho/Icmp6SendEcho2, GetBestRoute2.
// Nenhuma usa cmd/PowerShell. Fora do Windows devolvem "indisponível".
#include <cstdint>
#include <string>
#include <vector>

namespace vx::net {

struct ProbeResult {
    bool replied = false;
    double rttMs = 0;          // só válido se replied
    std::string status;        // "ok" | "timeout" | "unreachable" | "error"
    std::string detail;
};

// Resolve um nome (ou aceita um IP literal) para endereços; IPv4 primeiro.
bool resolveHost(const std::string &host, std::vector<std::string> &ips, std::string &err);

// ICMP echo síncrono (chamar fora da thread da UI). sourceIp é opcional (IPv4/IPv6 do mesmo tipo).
ProbeResult icmpPing(const std::string &ip, int timeoutMs, const std::string &sourceIp = {});

struct RouteInfo {
    bool ok = false;
    std::string error;
    uint32_t ifIndex = 0;
    std::string ifGuid;        // GUID do adaptador (formato canónico, sem chavetas)
    std::string nextHop;       // vazio = destino diretamente ligado (on-link)
    std::string sourceAddress; // IP local que o Windows usaria
    uint32_t metric = 0;
};

// Rota local preferida do Windows para o destino (GetBestRoute2). Só leitura.
RouteInfo bestRoute(const std::string &destIp);
int routeTableSize();          // nº de rotas (GetIpForwardTable2); -1 se indisponível

} // namespace vx::net
