#pragma once
// Route Scoring Engine (spec Smart Gaming Routing §7). Determinístico, sem Qt, sem rede.
// 1) elegibilidade (exclui o que não tem dados/saúde)  2) pontuação só dos elegíveis.
#include <algorithm>
#include <string>
#include <vector>

namespace vx::route {

enum class PathMode { Direct, LocalInterface, Relay };

inline const char *pathModeName(PathMode m)
{
    switch (m) {
    case PathMode::Direct: return "Direct";
    case PathMode::LocalInterface: return "Local Interface";
    case PathMode::Relay: return "Relay";
    }
    return "Direct";
}

struct PathMetrics {
    std::string id;
    std::string label;
    PathMode mode = PathMode::Direct;
    int samples = 0;               // sondas enviadas na janela
    int received = 0;              // respostas válidas
    double medianMs = -1;          // -1 = sem medição
    double p95Ms = -1;
    double jitterMs = -1;
    double lossPct = -1;
    double stabilityPct = -1;      // % das últimas janelas sem degradação; -1 = desconhecida
    bool measuredOnRealPath = true;// medido pelo caminho que seria realmente usado
    bool tunnelHealthy = true;     // só relevante para relays
    bool manifestValid = true;     // só relevante para relays
    bool inMaintenance = false;
    double relayLoadPct = -1;      // -1 = não aplicável
    int switchRisk = 0;            // 0 nenhum, 1 pode mudar IP de origem/NAT, 2 elevado
    bool disruptiveForbidden = false; // o perfil atual proíbe mudanças disruptivas
};

struct Limits {
    int minSamples = 8;
    double maxLossPct = 5.0;
    double maxJitterMs = 40.0;
};

enum class Eligibility {
    Eligible,
    InsufficientSamples,
    Unavailable,
    LossTooHigh,
    JitterTooHigh,
    TunnelDown,
    Maintenance,
    ManifestInvalid,
    DisruptiveBlocked,
    NotMeasuredOnRealPath
};

inline const char *eligibilityText(Eligibility e)
{
    switch (e) {
    case Eligibility::Eligible: return "Elegível";
    case Eligibility::InsufficientSamples: return "Amostras insuficientes";
    case Eligibility::Unavailable: return "Sem resposta";
    case Eligibility::LossTooHigh: return "Perda acima do limite";
    case Eligibility::JitterTooHigh: return "Jitter acima do limite";
    case Eligibility::TunnelDown: return "Túnel sem handshake";
    case Eligibility::Maintenance: return "Em manutenção";
    case Eligibility::ManifestInvalid: return "Manifesto inválido ou expirado";
    case Eligibility::DisruptiveBlocked: return "Mudança disruptiva proibida";
    case Eligibility::NotMeasuredOnRealPath: return "Não medido pelo caminho real";
    }
    return "Desconhecido";
}

inline Eligibility checkEligibility(const PathMetrics &m, const Limits &lim)
{
    if (m.mode == PathMode::Relay) {
        if (!m.manifestValid) return Eligibility::ManifestInvalid;
        if (m.inMaintenance) return Eligibility::Maintenance;
        if (!m.tunnelHealthy) return Eligibility::TunnelDown;
    }
    if (m.samples <= 0 || m.samples < lim.minSamples) return Eligibility::InsufficientSamples;
    if (m.received <= 0 || m.p95Ms < 0 || m.medianMs < 0) return Eligibility::Unavailable;
    if (!m.measuredOnRealPath) return Eligibility::NotMeasuredOnRealPath;
    if (m.lossPct < 0 || m.lossPct > lim.maxLossPct) return Eligibility::LossTooHigh;
    if (m.jitterMs >= 0 && m.jitterMs > lim.maxJitterMs) return Eligibility::JitterTooHigh;
    if (m.switchRisk > 0 && m.disruptiveForbidden) return Eligibility::DisruptiveBlocked;
    return Eligibility::Eligible;
}

inline double clamp01(double v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }

// Score 0..100 (maior = melhor). Pesos: 40% p95, 25% jitter, 25% perda, 10% estabilidade.
// Normalização absoluta (documentada): p95 0..150 ms, jitter 0..50 ms, perda 0..10 %.
// Penalizações: carga do relay acima de 70% (até -10) e risco de mudança de sessão (-5 por nível).
inline double score(const PathMetrics &m)
{
    const double p = 1.0 - clamp01(m.p95Ms / 150.0);
    const double j = 1.0 - clamp01((m.jitterMs < 0 ? 0.0 : m.jitterMs) / 50.0);
    const double l = 1.0 - clamp01((m.lossPct < 0 ? 100.0 : m.lossPct) / 10.0);
    const double s = m.stabilityPct < 0 ? 0.0 : clamp01(m.stabilityPct / 100.0);
    double v = 40.0 * p + 25.0 * j + 25.0 * l + 10.0 * s;
    if (m.relayLoadPct > 70.0) v -= clamp01((m.relayLoadPct - 70.0) / 30.0) * 10.0;
    v -= 5.0 * m.switchRisk;
    return v < 0 ? 0 : v;
}

struct Ranked {
    std::string id;
    Eligibility eligibility = Eligibility::Unavailable;
    double score = 0;   // só válido se Eligible
};

struct Choice {
    std::string bestId;            // vazio = nenhuma rota elegível
    std::string reason;
    std::vector<Ranked> ranking;   // todos os candidatos, elegíveis primeiro por score
};

// Escolhe a melhor rota elegível. Empate (diferença < 1 ponto): mantém a atual; depois menor risco; depois menor p95.
inline Choice chooseBest(const std::vector<PathMetrics> &candidates, const Limits &lim, const std::string &currentId)
{
    Choice c;
    const PathMetrics *best = nullptr;
    double bestScore = -1;
    for (const auto &m : candidates) {
        Ranked r;
        r.id = m.id;
        r.eligibility = checkEligibility(m, lim);
        if (r.eligibility == Eligibility::Eligible) {
            r.score = score(m);
            bool take = false;
            if (!best) take = true;
            else if (r.score > bestScore + 1.0) take = true;
            else if (r.score >= bestScore - 1.0) {
                if (m.id == currentId && best->id != currentId) take = true;
                else if (best->id != currentId) {
                    if (m.switchRisk < best->switchRisk) take = true;
                    else if (m.switchRisk == best->switchRisk && m.p95Ms < best->p95Ms) take = true;
                }
            }
            if (take) { best = &m; bestScore = r.score; }
        }
        c.ranking.push_back(r);
    }
    std::stable_sort(c.ranking.begin(), c.ranking.end(), [](const Ranked &a, const Ranked &b) {
        const bool ea = a.eligibility == Eligibility::Eligible, eb = b.eligibility == Eligibility::Eligible;
        if (ea != eb) return ea;
        return a.score > b.score;
    });
    if (!best) {
        c.reason = "Nenhuma rota elegível: faltam amostras ou as medições não respondem.";
        return c;
    }
    c.bestId = best->id;
    c.reason = std::string("Melhor rota elegível: ") + best->label + " (p95 " + std::to_string(static_cast<int>(best->p95Ms + 0.5)) +
               " ms, perda " + std::to_string(static_cast<int>(best->lossPct * 10 + 0.5) / 10) + "." +
               std::to_string(static_cast<int>(best->lossPct * 10 + 0.5) % 10) + " %).";
    return c;
}

} // namespace vx::route
