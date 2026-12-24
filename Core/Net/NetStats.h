#pragma once
// Estatísticas de rede. Tudo em milissegundos; timeouts NUNCA entram como 0 ms.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace vx::net {

// Uma amostra: rtt tem valor só quando houve resposta. Timeout = sem valor.
using Sample = std::optional<double>;

struct Summary {
    size_t sent = 0;
    size_t received = 0;
    double medianMs = 0, p95Ms = 0, meanMs = 0, minMs = 0, maxMs = 0;
    double jitterMs = 0;     // jitter VYTRIX (ver jitterMs)
    double lossPct = 0;      // perda observada = sem resposta / enviados
    bool hasRtt = false;     // há pelo menos 1 resposta
};

inline double median(std::vector<double> v)
{
    if (v.empty()) return 0;
    std::sort(v.begin(), v.end());
    const size_t n = v.size();
    return n % 2 ? v[n / 2] : (v[n / 2 - 1] + v[n / 2]) / 2.0;
}

// Percentil por "nearest rank": rank = ceil(p/100 * n).
inline double percentile(std::vector<double> v, double p)
{
    if (v.empty()) return 0;
    std::sort(v.begin(), v.end());
    size_t rank = static_cast<size_t>(std::ceil(p / 100.0 * static_cast<double>(v.size())));
    if (rank < 1) rank = 1;
    if (rank > v.size()) rank = v.size();
    return v[rank - 1];
}

// Jitter VYTRIX: média de |RTT[i] - RTT[i-1]| entre RTTs válidos consecutivos
// (os timeouts são ignorados). Não é a definição de todos os operadores (ver RFC 3393).
inline double jitterMs(const std::vector<double> &validRtts)
{
    if (validRtts.size() < 2) return 0;
    double sum = 0;
    for (size_t i = 1; i < validRtts.size(); ++i) sum += std::fabs(validRtts[i] - validRtts[i - 1]);
    return sum / static_cast<double>(validRtts.size() - 1);
}

inline Summary summarize(const std::vector<Sample> &samples)
{
    Summary s;
    std::vector<double> ok;
    for (const auto &x : samples) { ++s.sent; if (x) ok.push_back(*x); }
    s.received = ok.size();
    s.lossPct = s.sent ? 100.0 * static_cast<double>(s.sent - s.received) / static_cast<double>(s.sent) : 0;
    if (!ok.empty()) {
        s.hasRtt = true;
        s.medianMs = median(ok);
        s.p95Ms = percentile(ok, 95);
        double sum = 0; s.minMs = s.maxMs = ok.front();
        for (double d : ok) { sum += d; s.minMs = std::min(s.minMs, d); s.maxMs = std::max(s.maxMs, d); }
        s.meanMs = sum / static_cast<double>(ok.size());
        s.jitterMs = jitterMs(ok);
    }
    return s;
}

// Diagnóstico em linguagem simples. Prudente: ICMP pode ser bloqueado/limitado.
struct Diagnosis { std::string level; /* ok|info|warn|bad */ std::string text; };

inline Diagnosis diagnose(const Summary &gateway, bool hasGateway, const Summary &target)
{
    constexpr size_t kMin = 10;
    if (target.sent < kMin)
        return {"info", "A recolher amostras (mínimo " + std::to_string(kMin) + " para tirar conclusões)."};
    if (hasGateway && gateway.sent >= kMin && gateway.received == 0)
        return {"bad", "O gateway não responde ao ICMP. Provável problema na rede local (Wi-Fi, cabo ou router), "
                       "ou o router bloqueia ICMP."};
    if (hasGateway && gateway.sent >= kMin && gateway.lossPct > 2.0)
        return {"warn", "Há perda observada já no gateway: a causa está provavelmente na rede local (Wi-Fi/cabo/router)."};
    if (target.received == 0)
        return {"warn", "Sem resposta ICMP do destino. Pode ser bloqueio de ICMP no destino; isto não prova que não há "
                        "Internet. Experimenta outro destino para confirmar."};
    if (target.lossPct > 2.0)
        return {"warn", "Perda observada no destino com gateway estável: a causa está fora da tua rede local ou o destino "
                        "limita ICMP. Resultado inconclusivo para o tráfego do jogo."};
    if (target.jitterMs > std::max(20.0, target.medianMs * 0.5))
        return {"warn", "Jitter elevado (variação grande entre amostras consecutivas)."};
    return {"ok", "Sem anomalias nesta janela de medição. Isto descreve este destino agora, não o servidor do jogo."};
}

// Recomendação conservadora: B só é "consistentemente melhor" se vencer A em TODAS as rondas
// por pelo menos max(minAbsMs, minRelPct% de A) e houver rondas suficientes.
struct RoundPair { double aMs; double bMs; };

inline bool sustainedBetter(const std::vector<RoundPair> &rounds, size_t minRounds = 3,
                            double minAbsMs = 5.0, double minRelPct = 20.0)
{
    if (rounds.size() < minRounds) return false;
    for (const auto &r : rounds) {
        if (r.aMs <= 0 || r.bMs <= 0) return false;
        const double need = std::max(minAbsMs, r.aMs * minRelPct / 100.0);
        if (r.aMs - r.bMs < need) return false;
    }
    return true;
}

// Pressão de memória a partir de VÁRIOS indicadores (não de um só limite).
struct MemoryPressure { int level; /*0 baixa 1 moderada 2 alta 3 crítica*/ std::string text; };

inline MemoryPressure memoryPressure(double availPct, double commitPct)
{
    if (availPct < 5 || commitPct > 95)
        return {3, "Crítica: memória disponível ou commit quase esgotados. O Windows pode paginar muito."};
    if (availPct < 10 || commitPct > 90)
        return {2, "Alta: pouca memória disponível. Fechar aplicações que não usas pode ajudar."};
    if (availPct < 20 || commitPct > 75)
        return {1, "Moderada: o Windows ainda tem margem; a memória em cache é libertada quando precisa."};
    return {0, "Baixa: há memória disponível. Não é necessário libertar nada."};
}

// Processos que o VYTRIX nunca oferece para fechar.
inline bool isProtectedProcess(std::string name)
{
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    static const char *kProtected[] = {
        "system", "system idle process", "registry", "memory compression", "smss.exe", "csrss.exe", "wininit.exe",
        "winlogon.exe", "services.exe", "lsass.exe", "svchost.exe", "dwm.exe", "explorer.exe", "fontdrvhost.exe",
        "sihost.exe", "taskhostw.exe", "ctfmon.exe", "searchhost.exe", "startmenuexperiencehost.exe",
        "shellexperiencehost.exe", "runtimebroker.exe", "audiodg.exe", "spoolsv.exe", "lsaiso.exe",
        "msmpeng.exe", "nissrv.exe", "securityhealthservice.exe", "securityhealthsystray.exe", "vytrix.exe"};
    for (const char *p : kProtected) if (name == p) return true;
    return false;
}

} // namespace vx::net
