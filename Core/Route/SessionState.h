#pragma once
// Máquina de estados da sessão de jogo (spec §16.3). Transições validadas e registadas.
#include <cstdint>
#include <deque>
#include <string>

namespace vx::route {

enum class SessionState {
    Idle, LaunchingGame, DetectingGameProcess, DiscoveringEndpoints, MeasuringDirectRoute,
    MeasuringRelayCandidates, SelectingRoute, ApplyingRoute, VerifyingRoute, Monitoring,
    RouteDegraded, SwitchingRoute, RestoringRoute, DirectOnly, Unavailable, Error
};

inline const char *sessionStateName(SessionState s)
{
    switch (s) {
    case SessionState::Idle: return "Idle";
    case SessionState::LaunchingGame: return "LaunchingGame";
    case SessionState::DetectingGameProcess: return "DetectingGameProcess";
    case SessionState::DiscoveringEndpoints: return "DiscoveringEndpoints";
    case SessionState::MeasuringDirectRoute: return "MeasuringDirectRoute";
    case SessionState::MeasuringRelayCandidates: return "MeasuringRelayCandidates";
    case SessionState::SelectingRoute: return "SelectingRoute";
    case SessionState::ApplyingRoute: return "ApplyingRoute";
    case SessionState::VerifyingRoute: return "VerifyingRoute";
    case SessionState::Monitoring: return "Monitoring";
    case SessionState::RouteDegraded: return "RouteDegraded";
    case SessionState::SwitchingRoute: return "SwitchingRoute";
    case SessionState::RestoringRoute: return "RestoringRoute";
    case SessionState::DirectOnly: return "DirectOnly";
    case SessionState::Unavailable: return "Unavailable";
    case SessionState::Error: return "Error";
    }
    return "Idle";
}

// Texto honesto para a interface (spec §16.5).
inline const char *sessionStateText(SessionState s)
{
    switch (s) {
    case SessionState::Idle: return "Sem sessão de jogo";
    case SessionState::LaunchingGame: return "A iniciar jogo";
    case SessionState::DetectingGameProcess: return "A detetar sessão";
    case SessionState::DiscoveringEndpoints: return "A identificar destinos";
    case SessionState::MeasuringDirectRoute: return "A testar ligação direta";
    case SessionState::MeasuringRelayCandidates: return "A testar rotas alternativas";
    case SessionState::SelectingRoute: return "A escolher rota";
    case SessionState::ApplyingRoute: return "A aplicar rota";
    case SessionState::VerifyingRoute: return "A verificar rota aplicada";
    case SessionState::Monitoring: return "A monitorizar";
    case SessionState::RouteDegraded: return "Rota degradada — a procurar alternativa";
    case SessionState::SwitchingRoute: return "A mudar de rota";
    case SessionState::RestoringRoute: return "A restaurar";
    case SessionState::DirectOnly: return "A usar ligação direta — sem alternativa melhor";
    case SessionState::Unavailable: return "Indisponível";
    case SessionState::Error: return "Erro — ligação anterior mantida/restaurada";
    }
    return "";
}

inline bool transitionAllowed(SessionState from, SessionState to)
{
    using S = SessionState;
    if (from == to) return false;
    if (to == S::Error) return true;
    if (to == S::RestoringRoute) return from != S::Idle && from != S::RestoringRoute;
    switch (from) {
    case S::Idle: return to == S::LaunchingGame || to == S::DetectingGameProcess || to == S::Unavailable;
    case S::LaunchingGame: return to == S::DetectingGameProcess || to == S::Idle;
    case S::DetectingGameProcess: return to == S::DiscoveringEndpoints || to == S::Idle;
    case S::DiscoveringEndpoints: return to == S::MeasuringDirectRoute || to == S::Unavailable;
    case S::MeasuringDirectRoute: return to == S::MeasuringRelayCandidates || to == S::SelectingRoute || to == S::Unavailable;
    case S::MeasuringRelayCandidates: return to == S::SelectingRoute;
    case S::SelectingRoute: return to == S::ApplyingRoute || to == S::DirectOnly || to == S::Monitoring;
    case S::ApplyingRoute: return to == S::VerifyingRoute;
    case S::VerifyingRoute: return to == S::Monitoring;
    case S::Monitoring: return to == S::RouteDegraded || to == S::SwitchingRoute || to == S::DirectOnly;
    case S::DirectOnly: return to == S::RouteDegraded || to == S::SelectingRoute || to == S::Monitoring || to == S::SwitchingRoute;
    case S::RouteDegraded: return to == S::SwitchingRoute || to == S::Monitoring || to == S::SelectingRoute || to == S::DirectOnly;
    case S::SwitchingRoute: return to == S::VerifyingRoute;
    case S::RestoringRoute: return to == S::Idle;
    case S::Unavailable: return to == S::Idle || to == S::DetectingGameProcess || to == S::DiscoveringEndpoints;
    case S::Error: return to == S::Idle;
    }
    return false;
}

struct TransitionRecord {
    int64_t tsMs = 0;
    SessionState from = SessionState::Idle;
    SessionState to = SessionState::Idle;
    std::string reason;
    std::string result;
};

class SessionMachine {
public:
    SessionState state() const { return m_state; }
    // Devolve false (e não muda nada) se a transição for ilegal.
    bool go(SessionState to, const std::string &reason, int64_t nowMs, const std::string &result = "ok")
    {
        if (!transitionAllowed(m_state, to)) return false;
        m_log.push_back({nowMs, m_state, to, reason, result});
        while (m_log.size() > kMaxLog) m_log.pop_front();
        m_state = to;
        return true;
    }
    const std::deque<TransitionRecord> &log() const { return m_log; }
    static constexpr size_t kMaxLog = 500;

private:
    SessionState m_state = SessionState::Idle;
    std::deque<TransitionRecord> m_log;
};

} // namespace vx::route
