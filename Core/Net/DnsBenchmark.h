#pragma once
// Benchmark DNS: envia consultas DNS reais diretamente a cada resolver (nunca ICMP).
#include <atomic>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "DnsPacket.h"
#include "IpAddr.h"
#include "NetStats.h"

namespace vx::net {

// Transporte abstrato (UDP real em produção, simulado nos testes).
class IDnsTransport {
public:
    virtual ~IDnsTransport() = default;
    // Envia a pergunta e espera a resposta. Devolve false em timeout/erro (err = "timeout" | texto).
    virtual bool exchange(const std::string &server, uint16_t port, const std::vector<uint8_t> &query,
                          int timeoutMs, std::vector<uint8_t> &response, double &elapsedMs, std::string &err) = 0;
};

class UdpDnsTransport : public IDnsTransport {
public:
    // sourceAddress (opcional): IP local do adaptador escolhido; o socket é associado a ele.
    explicit UdpDnsTransport(std::string sourceAddress = {}) : m_source(std::move(sourceAddress)) {}
    bool exchange(const std::string &server, uint16_t port, const std::vector<uint8_t> &query,
                  int timeoutMs, std::vector<uint8_t> &response, double &elapsedMs, std::string &err) override;
private:
    std::string m_source;
};

struct Resolver {
    std::string id;       // ex.: "cloudflare"
    std::string label;    // ex.: "Cloudflare"
    std::string note;     // ex.: "Standard"
    std::string server;   // IP (v4 ou v6)
    IpFamily family = IpFamily::V4;
};

struct BenchConfig {
    std::vector<std::string> domains = {"www.wikipedia.org", "www.microsoft.com", "www.cloudflare.com",
                                        "www.amazon.com", "www.github.com"};
    bool includeAAAA = false;     // AAAA só quando o utilizador tem IPv6
    int warmupPerResolver = 1;    // consultas de aquecimento (não contam)
    int rounds = 4;
    int timeoutMs = 1500;
    uint16_t port = 53;
};

struct ResolverResult {
    Resolver resolver;
    std::vector<Sample> samples;  // só consultas medidas; timeout = sem valor
    Summary summary;              // RTT das respostas válidas
    int answers = 0, nxdomain = 0, serverErrors = 0, malformed = 0, timeouts = 0, sendErrors = 0;
    double successPct = 0;        // respostas válidas (Answer) / medidas
};

// Se o melhor é claramente melhor que o segundo (≥ max(2 ms, 15%)) e fiável (≥ 90% sucesso),
// devolve o índice; caso contrário vazio ("resultados semelhantes").
std::optional<size_t> pickBestResolver(const std::vector<ResolverResult> &results);

using BenchProgress = std::function<void(double fraction, const std::string &what)>;

std::vector<ResolverResult> runDnsBenchmark(const std::vector<Resolver> &resolvers, const BenchConfig &cfg,
                                            IDnsTransport &transport, const std::atomic<bool> &cancel,
                                            const BenchProgress &progress = {});

} // namespace vx::net
