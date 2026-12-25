#pragma once
// Priorização local e reversível do tráfego de jogos (QoS/DSCP). Sem relays externos.
#include <algorithm>
#include <cctype>
#include <string>
#include <string_view>
#include <vector>

namespace vytrix::network {

inline constexpr int kGameDscpEf = 46;          // Expedited Forwarding
inline constexpr const char *kQosPolicyPrefix = "VYTRIX-Game-";

inline std::string lowerExe(std::string_view value)
{
    std::string out(value);
    const auto slash = out.find_last_of("/\\");
    if (slash != std::string::npos) out = out.substr(slash + 1);
    std::transform(out.begin(), out.end(), out.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

inline bool isSafeQosExecutable(std::string_view exeName)
{
    const std::string name = lowerExe(exeName);
    if (name.size() < 5 || name.size() > 80) return false;
    if (name.find("..") != std::string::npos) return false;
    if (name.find('\\') != std::string::npos || name.find('/') != std::string::npos) return false;
    if (name.substr(name.size() - 4) != ".exe") return false;
    for (unsigned char c : name) {
        if (!(std::isalnum(c) || c == '.' || c == '_' || c == '-')) return false;
    }
    return true;
}

// Processos de streaming / browser nunca recebem DSCP de jogo: o Netflix continua best-effort.
inline bool isStreamingOrBrowserProcess(std::string_view exeName)
{
    const std::string name = lowerExe(exeName);
    static constexpr std::string_view kNames[] = {
        "netflix.exe", "chrome.exe", "msedge.exe", "firefox.exe", "opera.exe",
        "brave.exe", "spotify.exe", "vlc.exe", "wmplayer.exe", "video.ui.exe",
        "applicationframehost.exe", "disneyplus.exe", "primevideo.exe"
    };
    for (const auto n : kNames)
        if (name == n) return true;
    return false;
}

inline bool shouldPrioritizeGameProcess(std::string_view exeName)
{
    return isSafeQosExecutable(exeName) && !isStreamingOrBrowserProcess(exeName);
}

inline std::string qosPolicyName(std::string_view exeName)
{
    std::string name = lowerExe(exeName);
    for (char &c : name)
        if (c == '.') c = '-';
    return std::string(kQosPolicyPrefix) + name;
}

inline const std::vector<std::string> &builtinGameExecutables()
{
    static const std::vector<std::string> kGames = {
        "FortniteClient-Win64-Shipping.exe",
        "FortniteClient-Win64-Shipping_EAC_EOS.exe"
    };
    return kGames;
}

} // namespace vytrix::network
