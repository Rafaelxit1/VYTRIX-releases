#pragma once
// Propriedade das rotas geridas (spec §5.3 e §10.3): o VYTRIX só remove o que ele próprio criou.
// Só rotas host IPv4 (/32) para um destino público; nunca default, nunca prefixos largos.
#include <array>
#include <cstdint>
#include <sstream>
#include <string>
#include <vector>

#include "IpAddr.h"

namespace vx::route {

inline constexpr int kLedgerVersion = 1;

struct ManagedRoute {
    std::string destination;     // IPv4 literal
    int prefixLen = 32;
    uint64_t ifLuid = 0;
    uint32_t ifIndex = 0;        // informativo (não persistente)
    std::string nextHop;         // IPv4 literal (gateway da interface escolhida)
    uint32_t metric = 1;
    int64_t createdAtMs = 0;
    std::string reason;          // motivo legível (sem dados sensíveis)

    bool sameKey(const ManagedRoute &o) const
    {
        return destination == o.destination && prefixLen == o.prefixLen && ifLuid == o.ifLuid && nextHop == o.nextHop;
    }
};

inline bool isPublicIPv4(const std::string &ip)
{
    std::array<uint8_t, 4> a{};
    if (!vx::net::parseIPv4(ip, &a)) return false;
    if (a[0] == 0 || a[0] == 127 || a[0] >= 224) return false;           // 0/8, loopback, multicast, reservados
    if (a[0] == 169 && a[1] == 254) return false;                        // link-local
    if (vx::net::isPrivateV4(ip)) return false;
    if (a[0] == 100 && a[1] >= 64 && a[1] <= 127) return false;          // CGNAT
    return true;
}

// Devolve true se a rota pode ser criada pelo VYTRIX.
inline bool validateManagedRoute(const ManagedRoute &r, std::string &err)
{
    if (r.prefixLen != 32) { err = "Só são permitidas rotas host (/32)."; return false; }
    if (!isPublicIPv4(r.destination)) { err = "Destino inválido ou não público."; return false; }
    if (r.ifLuid == 0) { err = "Interface inválida."; return false; }
    std::array<uint8_t, 4> nh{};
    if (!vx::net::parseIPv4(r.nextHop, &nh)) { err = "Next-hop inválido."; return false; }
    if ((nh[0] == 0 && nh[1] == 0 && nh[2] == 0 && nh[3] == 0) || nh[0] == 127 || nh[0] >= 224) { err = "Next-hop não permitido."; return false; }
    if (r.metric == 0 || r.metric > 9999) { err = "Métrica fora do intervalo."; return false; }
    return true;
}

class RouteLedger {
public:
    bool add(const ManagedRoute &r, std::string &err)
    {
        if (!validateManagedRoute(r, err)) return false;
        for (const auto &e : m_routes)
            if (e.destination == r.destination) { err = "Já existe uma rota gerida para este destino."; return false; }
        if (m_routes.size() >= kMaxRoutes) { err = "Limite de rotas geridas atingido."; return false; }
        m_routes.push_back(r);
        return true;
    }
    // Só devolve true se a entrada pertence ao VYTRIX (chave exata).
    bool owns(const ManagedRoute &r) const
    {
        for (const auto &e : m_routes) if (e.sameKey(r)) return true;
        return false;
    }
    bool remove(const ManagedRoute &r)
    {
        for (size_t i = 0; i < m_routes.size(); ++i)
            if (m_routes[i].sameKey(r)) { m_routes.erase(m_routes.begin() + static_cast<long>(i)); return true; }
        return false;
    }
    const std::vector<ManagedRoute> &routes() const { return m_routes; }
    bool empty() const { return m_routes.empty(); }

    std::string toText() const
    {
        std::ostringstream o;
        o << "VYTRIX-ROUTES " << kLedgerVersion << "\n";
        for (const auto &r : m_routes)
            o << r.destination << '\t' << r.prefixLen << '\t' << r.ifLuid << '\t' << r.nextHop << '\t' << r.metric << '\t' << r.createdAtMs << '\n';
        return o.str();
    }
    // Rejeita versão desconhecida ou linhas inválidas (nunca "meio" carrega).
    bool fromText(const std::string &text, std::string &err)
    {
        std::istringstream in(text);
        std::string header;
        std::getline(in, header);
        if (header != std::string("VYTRIX-ROUTES ") + std::to_string(kLedgerVersion)) { err = "Versão do ledger desconhecida."; return false; }
        std::vector<ManagedRoute> parsed;
        std::string line;
        while (std::getline(in, line)) {
            if (line.empty()) continue;
            std::vector<std::string> f;
            std::string cur;
            for (char c : line) { if (c == '\t') { f.push_back(cur); cur.clear(); } else cur.push_back(c); }
            f.push_back(cur);
            if (f.size() != 6) { err = "Linha inválida no ledger."; return false; }
            ManagedRoute r;
            try {
                r.destination = f[0];
                r.prefixLen = std::stoi(f[1]);
                r.ifLuid = std::stoull(f[2]);
                r.nextHop = f[3];
                r.metric = static_cast<uint32_t>(std::stoul(f[4]));
                r.createdAtMs = std::stoll(f[5]);
            } catch (...) { err = "Valor numérico inválido no ledger."; return false; }
            std::string verr;
            if (!validateManagedRoute(r, verr)) { err = "Rota inválida no ledger: " + verr; return false; }
            parsed.push_back(r);
        }
        m_routes = parsed;
        return true;
    }

    static constexpr size_t kMaxRoutes = 32;

private:
    std::vector<ManagedRoute> m_routes;
};

} // namespace vx::route
