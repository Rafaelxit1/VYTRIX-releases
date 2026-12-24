#pragma once
// Camada de sistema do Smart Route Engine (sem Qt). Windows: IP Helper. Fora do Windows: "indisponível".
// Só toca em rotas host IPv4 criadas pelo VYTRIX (ver RouteOwnership.h). Nada de route.exe/netsh/PowerShell.
#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

#include "RouteOwnership.h"

namespace vx::route {

struct IfaceInfo {
    uint64_t luid = 0;
    uint32_t index = 0;
    std::string guid;          // sem chavetas, minúsculas
    std::string name;
    std::string description;
    uint32_t ifType = 0;       // IANA ifType (6 = Ethernet, 71 = Wi-Fi, 131 = túnel)
    bool up = false;
    std::string ipv4;          // primeiro IPv4 unicast
    std::string gateway;       // gateway IPv4 da interface (vazio se não houver)
    uint32_t metric = 0;
    bool looksVirtualOrVpn = false;
};

struct Hop {
    int ttl = 0;
    std::string address;       // vazio = sem resposta ICMP (não é necessariamente perda real)
    int tries = 0;
    int replies = 0;
    double minMs = -1;
    double medianMs = -1;
    bool reachedDestination = false;
};

struct TraceResult {
    bool ok = false;
    std::string error;
    std::string method = "ICMP (TTL incremental)";
    bool destinationReached = false;
    std::vector<Hop> hops;
};

bool systemAvailable();                       // true no Windows
bool isElevated();                            // processo com token elevado
std::vector<IfaceInfo> listInterfaces();      // interfaces IPv4 ativas
uint64_t luidFromIndex(uint32_t ifIndex);     // 0 se inválido

// Traceroute limitado (maxHops<=30, tries<=3). Cancelável. Sem flood: 1 sonda de cada vez.
TraceResult traceRoute(const std::string &destIpv4, int maxHops, int tries, int timeoutMs,
                       const std::string &sourceIpv4, const std::atomic<bool> *cancel);

// Escrita de rotas (exige administrador). Cada operação valida, executa e RELÊ a tabela.
bool createHostRoute(const ManagedRoute &r, std::string &err);
bool deleteHostRoute(const ManagedRoute &r, std::string &err);
bool hostRouteExists(const ManagedRoute &r);  // entrada exata presente na tabela ativa

struct ProcInfo {
    uint32_t pid = 0;
    uint64_t creationTime = 0;   // FILETIME de criação: com o PID identifica a instância (PID pode ser reutilizado)
    std::string exeName;
    std::string path;            // caminho completo normalizado ('\\'), vazio se não legível
};

// Processos cujo nome de executável coincide (comparação sem maiúsculas) com algum dos nomes dados.
std::vector<ProcInfo> findProcesses(const std::vector<std::string> &exeNames);
// O processo com este PID continua vivo e é a MESMA instância (mesmo instante de criação)?
bool sameProcessAlive(uint32_t pid, uint64_t creationTime);

struct TcpEndpoint {
    std::string remoteIp;
    uint16_t remotePort = 0;
};
// Ligações TCP estabelecidas (IPv4) do processo. Observação passiva via tabela de sockets do Windows;
// o UDP não expõe destino remoto nesta API: a sessão UDP não é identificável por aqui.
std::vector<TcpEndpoint> tcpEndpointsForPid(uint32_t pid);

bool interfaceOctets(uint64_t luid, uint64_t &inOctets, uint64_t &outOctets);

} // namespace vx::route
