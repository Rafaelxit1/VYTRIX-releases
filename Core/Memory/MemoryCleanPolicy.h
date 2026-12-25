#pragma once
// Regras puras da limpeza segura de RAM: quem pode ter o working set aparado.
// Nunca autoriza terminar processos.
#include "Net/NetStats.h"

#include <algorithm>
#include <cctype>
#include <string>
#include <string_view>
#include <vector>

namespace vytrix::memory {

inline std::string lowerCopy(std::string_view value)
{
    std::string out(value);
    std::transform(out.begin(), out.end(), out.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

inline std::string fileNameOf(std::string_view path)
{
    const auto slash = path.find_last_of("/\\");
    return lowerCopy(slash == std::string_view::npos ? path : path.substr(slash + 1));
}

inline bool isAntiCheatProcess(std::string_view exeName)
{
    const std::string name = fileNameOf(exeName);
    static constexpr std::string_view kNames[] = {
        "easyanticheat.exe", "easyanticheat_eos.exe", "easyanticheat_x64.exe",
        "beservice.exe", "bedaisy.sys", "battleye.exe",
        "vgc.exe", "vgtray.exe", "vgk.sys",
        "faceitclient.exe", "faceitservice.exe",
        "ricochet.exe", "codbrokerinstaller.exe"
    };
    for (const auto n : kNames)
        if (name == n) return true;
    return name.find("easyanticheat") != std::string::npos
        || name.find("battleye") != std::string::npos
        || name.find("vanguard") != std::string::npos;
}

inline bool isVytrixProcess(std::string_view exeName)
{
    const std::string name = fileNameOf(exeName);
    return name == "vytrix.exe" || name == "vytrixupdater.exe"
        || name == "vytrixservice.exe" || name == "vytrixrecovery.exe";
}

inline bool matchesExclusion(std::string_view exeName, std::string_view path,
                             const std::vector<std::string> &exclusions)
{
    const std::string name = fileNameOf(exeName);
    const std::string full = lowerCopy(path);
    for (const auto &raw : exclusions) {
        const std::string item = lowerCopy(raw);
        if (item.empty()) continue;
        if (item == name || item == full) return true;
        if (!full.empty() && (full.size() >= item.size())
            && full.compare(full.size() - item.size(), item.size(), item) == 0
            && (item.find('\\') != std::string::npos || item.find('/') != std::string::npos))
            return true;
        if (fileNameOf(item) == name) return true;
    }
    return false;
}

struct TrimDecision {
    bool allow = false;
    std::string reason;
};

// Decide se um processo pode ter o working set aparado. Nunca fecha nem termina nada.
inline TrimDecision canTrimWorkingSet(std::string_view exeName, std::string_view path,
                                      bool serviceHost, bool windowsComponent,
                                      const std::vector<std::string> &exclusions)
{
    const std::string name = fileNameOf(exeName);
    if (name.empty()) return {false, "sem nome"};
    if (vx::net::isProtectedProcess(name) || vx::net::isProtectedProcess(std::string(exeName)))
        return {false, "processo protegido do Windows"};
    if (isVytrixProcess(name)) return {false, "processo do VYTRIX"};
    if (isAntiCheatProcess(name)) return {false, "anti-cheat"};
    if (serviceHost) return {false, "serviço do Windows"};
    if (windowsComponent) return {false, "componente do Windows"};
    if (matchesExclusion(name, path, exclusions)) return {false, "lista de permissões"};
    if (path.empty()) return {false, "caminho inacessível"};
    return {true, {}};
}

inline bool validAutoTrigger(std::string_view trigger)
{
    return trigger == "game" || trigger == "threshold";
}

inline bool validAutoIntervalMinutes(int minutes)
{
    return minutes == 15 || minutes == 30 || minutes == 60 || minutes == 120;
}

} // namespace vytrix::memory
