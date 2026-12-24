#pragma once
// Controlador de troca de rota (spec §5): histerese, cooldown, limite de trocas, manual lock,
// adiamento de mudanças disruptivas. Puro: recebe observações, devolve decisões. Não toca na rede.
#include <cstdint>
#include <deque>
#include <string>

namespace vx::route {

enum class SwitchMode { MonitorOnly, BestLocalInterface, RelayAuto, ManualLock };

inline const char *switchModeName(SwitchMode m)
{
    switch (m) {
    case SwitchMode::MonitorOnly: return "Monitor Only";
    case SwitchMode::BestLocalInterface: return "Best Local Interface";
    case SwitchMode::RelayAuto: return "Relay Auto";
    case SwitchMode::ManualLock: return "Manual Lock";
    }
    return "Monitor Only";
}

struct SwitchConfig {
    SwitchMode mode = SwitchMode::MonitorOnly;
    bool autoSwitch = false;          // "Automatic Route Switching"
    bool manualLock = false;
    bool deferDisruptive = true;      // adia mudanças que podem cortar a partida
    int minWindows = 3;               // janelas consecutivas com melhoria
    double minImprovePct = 12.0;      // melhoria relativa do p95 exigida...
    double minImproveMs = 8.0;        // ...E melhoria absoluta mínima (ambas)
    int degradeSustainSec = 12;       // degradação sustentada exigida para trocar durante a sessão
    int minStableSec = 60;            // tempo mínimo entre trocas
    int maxSwitchesPerHour = 4;
    int failCooldownSec = 300;        // após falha/rollback
};

enum class Action { Stay, Recommend, Switch, Defer, Blocked };

inline const char *actionName(Action a)
{
    switch (a) {
    case Action::Stay: return "Stay";
    case Action::Recommend: return "Recommend";
    case Action::Switch: return "Switch";
    case Action::Defer: return "Defer";
    case Action::Blocked: return "Blocked";
    }
    return "Stay";
}

struct Decision {
    Action action = Action::Stay;
    std::string targetId;
    std::string reason;
};

struct WindowObservation {
    int64_t nowMs = 0;
    std::string currentId;
    double currentP95 = -1;
    bool currentDegraded = false;     // a rota atual está degradada nesta janela
    std::string bestId;               // melhor elegível (pode ser == currentId ou vazio)
    double bestP95 = -1;
    bool bestDisruptive = false;      // trocar pode mudar IP de origem/NAT
    bool sessionActive = false;       // há uma partida em curso
    bool criticalFault = false;       // serviço em baixo, canal de controlo comprometido, etc.
};

class SwitchController {
public:
    explicit SwitchController(const SwitchConfig &cfg = {}) : m_cfg(cfg) {}
    void setConfig(const SwitchConfig &cfg) { m_cfg = cfg; }
    const SwitchConfig &config() const { return m_cfg; }
    void reset()
    {
        m_candidate.clear();
        m_improveWindows = 0;
        m_degradedSinceMs = -1;
    }

    // Chamar uma vez por janela de medição.
    Decision observe(const WindowObservation &o)
    {
        // acompanhar degradação sustentada
        if (o.currentDegraded) { if (m_degradedSinceMs < 0) m_degradedSinceMs = o.nowMs; }
        else m_degradedSinceMs = -1;

        const bool better = !o.bestId.empty() && o.bestId != o.currentId && improves(o.currentP95, o.bestP95);
        if (!better) {
            m_candidate.clear();
            m_improveWindows = 0;
            return {Action::Stay, {}, o.bestId.empty() ? "Sem rota alternativa elegível." : "Sem alternativa claramente melhor."};
        }
        if (m_candidate != o.bestId) { m_candidate = o.bestId; m_improveWindows = 0; }
        ++m_improveWindows;
        if (m_improveWindows < m_cfg.minWindows)
            return {Action::Stay, {}, "A confirmar melhoria sustentada (" + std::to_string(m_improveWindows) + "/" + std::to_string(m_cfg.minWindows) + " janelas)."};

        if (o.criticalFault) return {Action::Blocked, o.bestId, "Estado crítico: troca bloqueada."};
        if (m_cfg.manualLock || m_cfg.mode == SwitchMode::ManualLock) return {Action::Blocked, o.bestId, "Manual Lock ativo: sem trocas automáticas."};
        if (m_cfg.mode == SwitchMode::MonitorOnly) return {Action::Recommend, o.bestId, "Monitor Only: a alternativa é só uma recomendação."};
        if (!m_cfg.autoSwitch) return {Action::Recommend, o.bestId, "Troca automática desligada: a alternativa é só uma recomendação."};

        if (m_lastFailMs >= 0 && o.nowMs - m_lastFailMs < static_cast<int64_t>(m_cfg.failCooldownSec) * 1000)
            return {Action::Stay, o.bestId, "Cooldown após falha anterior."};
        if (m_lastSwitchMs >= 0 && o.nowMs - m_lastSwitchMs < static_cast<int64_t>(m_cfg.minStableSec) * 1000)
            return {Action::Stay, o.bestId, "Tempo mínimo de estabilidade desde a última troca."};
        while (!m_switches.empty() && o.nowMs - m_switches.front() > 3600LL * 1000) m_switches.pop_front();
        if (static_cast<int>(m_switches.size()) >= m_cfg.maxSwitchesPerHour)
            return {Action::Blocked, o.bestId, "Limite de trocas por hora atingido."};

        if (o.sessionActive) {
            const bool sustained = m_degradedSinceMs >= 0 && o.nowMs - m_degradedSinceMs >= static_cast<int64_t>(m_cfg.degradeSustainSec) * 1000;
            if (!sustained)
                return {Action::Stay, o.bestId, "A rota atual não está degradada de forma sustentada: não se muda a meio da partida."};
            if (o.bestDisruptive && m_cfg.deferDisruptive)
                return {Action::Defer, o.bestId, "Mudança adiada para não interromper a partida."};
        }
        return {Action::Switch, o.bestId, "Melhoria sustentada confirmada."};
    }

    void recordSwitch(int64_t nowMs, bool success)
    {
        if (success) { m_lastSwitchMs = nowMs; m_switches.push_back(nowMs); }
        else m_lastFailMs = nowMs;
        m_candidate.clear();
        m_improveWindows = 0;
    }

    // Exposto para testes/UI.
    int improveWindows() const { return m_improveWindows; }

    bool improves(double currentP95, double candidateP95) const
    {
        if (currentP95 <= 0 || candidateP95 < 0) return false;
        const double diff = currentP95 - candidateP95;
        return diff >= m_cfg.minImproveMs && diff * 100.0 / currentP95 >= m_cfg.minImprovePct;
    }

private:
    SwitchConfig m_cfg;
    std::string m_candidate;
    int m_improveWindows = 0;
    int64_t m_degradedSinceMs = -1;
    int64_t m_lastSwitchMs = -1;
    int64_t m_lastFailMs = -1;
    std::deque<int64_t> m_switches;
};

} // namespace vx::route
