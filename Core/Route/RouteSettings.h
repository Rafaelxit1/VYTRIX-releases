#pragma once
// Definições de Network Routing (spec §8 e §16.1): valores, migração/clamp e estado EFETIVO de cada controlo.
// A preferência configurada nunca é apresentada como estado operacional.
#include <algorithm>
#include <map>
#include <string>

#include "RouteSwitch.h"

namespace vx::route {

inline constexpr int kSettingsSchema = 1;

struct RouteSettings {
    int schemaVersion = kSettingsSchema;
    bool autoOptimize = false;            // "Optimização automática de jogos" (principal)
    bool autoGameDetection = true;
    bool smartRouteEngine = false;
    bool liveMonitoring = false;
    bool autoSelectBest = false;
    bool autoSwitching = false;
    bool preferLocalInterface = false;
    bool relayNetwork = false;
    bool autoRelaySelection = false;
    bool perGameRouting = false;
    bool notifications = true;
    bool restoreOnGameExit = true;
    bool deferDisruptive = true;
    bool fallbackToDirect = true;
    bool manualLock = false;
    bool startMonitoringWithWindows = false;
    std::string mode = "monitor";         // monitor | local | relay | lock
    int intervalSec = 5;
    int minSamples = 8;
    double maxLossPct = 5.0;
    double maxJitterMs = 40.0;
    double minImprovePct = 12.0;
    double minImproveMs = 8.0;
    int cooldownSec = 60;
    int maxSwitchesPerHour = 4;
    std::string region = "auto";          // auto | EU-GB | EU-FR | EU-DE
};

inline const char *const kBoolKeys[] = {
    "autoOptimize", "autoGameDetection", "smartRouteEngine", "liveMonitoring", "autoSelectBest", "autoSwitching",
    "preferLocalInterface", "relayNetwork", "autoRelaySelection", "perGameRouting", "notifications",
    "restoreOnGameExit", "deferDisruptive", "fallbackToDirect", "manualLock", "startMonitoringWithWindows"};

inline bool *boolField(RouteSettings &s, const std::string &k)
{
    if (k == "autoOptimize") return &s.autoOptimize;
    if (k == "autoGameDetection") return &s.autoGameDetection;
    if (k == "smartRouteEngine") return &s.smartRouteEngine;
    if (k == "liveMonitoring") return &s.liveMonitoring;
    if (k == "autoSelectBest") return &s.autoSelectBest;
    if (k == "autoSwitching") return &s.autoSwitching;
    if (k == "preferLocalInterface") return &s.preferLocalInterface;
    if (k == "relayNetwork") return &s.relayNetwork;
    if (k == "autoRelaySelection") return &s.autoRelaySelection;
    if (k == "perGameRouting") return &s.perGameRouting;
    if (k == "notifications") return &s.notifications;
    if (k == "restoreOnGameExit") return &s.restoreOnGameExit;
    if (k == "deferDisruptive") return &s.deferDisruptive;
    if (k == "fallbackToDirect") return &s.fallbackToDirect;
    if (k == "manualLock") return &s.manualLock;
    if (k == "startMonitoringWithWindows") return &s.startMonitoringWithWindows;
    return nullptr;
}

inline bool parseBool(const std::string &v, bool def)
{
    if (v == "true" || v == "1") return true;
    if (v == "false" || v == "0") return false;
    return def;
}
template <typename T> T clampv(T v, T lo, T hi) { return std::max(lo, std::min(hi, v)); }

// Carrega de um mapa chave→texto: chaves em falta ficam no valor por omissão (migração sem perder valores
// existentes); valores fora do intervalo são limitados; texto inválido volta ao valor por omissão.
inline RouteSettings settingsFromMap(const std::map<std::string, std::string> &m)
{
    RouteSettings s;
    for (const char *k : kBoolKeys) {
        auto it = m.find(k);
        if (it != m.end()) { bool *f = boolField(s, k); *f = parseBool(it->second, *f); }
    }
    auto num = [&](const char *k, double def) {
        auto it = m.find(k);
        if (it == m.end()) return def;
        try { size_t used = 0; const double v = std::stod(it->second, &used); return used == it->second.size() ? v : def; }
        catch (...) { return def; }
    };
    s.intervalSec = clampv(static_cast<int>(num("intervalSec", s.intervalSec)), 2, 60);
    s.minSamples = clampv(static_cast<int>(num("minSamples", s.minSamples)), 3, 60);
    s.maxLossPct = clampv(num("maxLossPct", s.maxLossPct), 0.0, 50.0);
    s.maxJitterMs = clampv(num("maxJitterMs", s.maxJitterMs), 1.0, 500.0);
    s.minImprovePct = clampv(num("minImprovePct", s.minImprovePct), 5.0, 90.0);
    s.minImproveMs = clampv(num("minImproveMs", s.minImproveMs), 1.0, 200.0);
    s.cooldownSec = clampv(static_cast<int>(num("cooldownSec", s.cooldownSec)), 15, 3600);
    s.maxSwitchesPerHour = clampv(static_cast<int>(num("maxSwitchesPerHour", s.maxSwitchesPerHour)), 1, 30);
    auto mode = m.find("mode");
    if (mode != m.end() && (mode->second == "monitor" || mode->second == "local" || mode->second == "relay" || mode->second == "lock")) s.mode = mode->second;
    auto reg = m.find("region");
    if (reg != m.end() && (reg->second == "auto" || reg->second == "EU-GB" || reg->second == "EU-FR" || reg->second == "EU-DE")) s.region = reg->second;
    s.schemaVersion = kSettingsSchema;
    return s;
}

inline std::map<std::string, std::string> settingsToMap(const RouteSettings &sIn)
{
    RouteSettings s = sIn;
    std::map<std::string, std::string> m;
    for (const char *k : kBoolKeys) m[k] = *boolField(s, k) ? "true" : "false";
    m["intervalSec"] = std::to_string(s.intervalSec);
    m["minSamples"] = std::to_string(s.minSamples);
    m["maxLossPct"] = std::to_string(s.maxLossPct);
    m["maxJitterMs"] = std::to_string(s.maxJitterMs);
    m["minImprovePct"] = std::to_string(s.minImprovePct);
    m["minImproveMs"] = std::to_string(s.minImproveMs);
    m["cooldownSec"] = std::to_string(s.cooldownSec);
    m["maxSwitchesPerHour"] = std::to_string(s.maxSwitchesPerHour);
    m["mode"] = s.mode;
    m["region"] = s.region;
    m["schemaVersion"] = std::to_string(s.schemaVersion);
    return m;
}

inline SwitchConfig toSwitchConfig(const RouteSettings &s)
{
    SwitchConfig c;
    c.mode = s.mode == "local" ? SwitchMode::BestLocalInterface
           : s.mode == "relay" ? SwitchMode::RelayAuto
           : s.mode == "lock" ? SwitchMode::ManualLock : SwitchMode::MonitorOnly;
    c.autoSwitch = s.autoSwitching;
    c.manualLock = s.manualLock;
    c.deferDisruptive = s.deferDisruptive;
    c.minImprovePct = s.minImprovePct;
    c.minImproveMs = s.minImproveMs;
    c.minStableSec = s.cooldownSec;
    c.maxSwitchesPerHour = s.maxSwitchesPerHour;
    return c;
}

// Ambiente real em que as funções podem operar.
struct Env {
    bool engineAvailable = true;     // plataforma suporta o motor (Windows)
    bool isAdmin = false;            // necessário para escrever rotas
    bool relayConfigured = false;    // existem relays reais publicados
    bool perAppBackend = false;      // driver/backend por aplicação disponível
    bool startupMonitoring = false;  // arranque com o Windows implementado (serviço de monitorização)
};

// Estado efetivo mostrado ao lado de cada controlo: nunca um toggle "verde" sem dependência.
inline std::string controlStatus(const std::string &key, const RouteSettings &sIn, const Env &env)
{
    RouteSettings s = sIn;
    bool *f = boolField(s, key);
    if (!f) return "Error";
    const bool on = *f;
    if (!env.engineAvailable) return "Unavailable";
    if (key == "relayNetwork" || key == "autoRelaySelection") return env.relayConfigured ? (on ? "Enabled" : "Disabled") : "Needs relay configuration";
    if (key == "startMonitoringWithWindows") return env.startupMonitoring ? (on ? "Enabled" : "Disabled") : "Unavailable";
    if (key == "perGameRouting") return env.perAppBackend ? (on ? "Enabled" : "Disabled") : "Unavailable";
    if (key == "autoSwitching" || key == "preferLocalInterface") {
        if (on && !env.isAdmin) return "Needs administrator";
        return on ? "Enabled" : "Disabled";
    }
    return on ? "Enabled" : "Disabled";
}

} // namespace vx::route
