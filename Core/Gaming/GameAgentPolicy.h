#pragma once

#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <algorithm>
#include <cctype>

namespace vx::gaming {

struct KnownGame {
    std::string_view id;
    std::string_view title;
    std::array<std::string_view, 3> processNames;
};

// Only the actual game executables are listed. Launchers, anti-cheat services,
// crash reporters and helper processes are intentionally excluded.
inline constexpr std::array<KnownGame, 13> kKnownGames{{
    {"fortnite", "Fortnite", {"FortniteClient-Win64-Shipping.exe", "", ""}},
    {"counter-strike-2", "Counter-Strike 2", {"cs2.exe", "", ""}},
    {"valorant", "VALORANT", {"VALORANT-Win64-Shipping.exe", "", ""}},
    {"rocket-league", "Rocket League", {"RocketLeague.exe", "", ""}},
    {"apex-legends", "Apex Legends", {"r5apex.exe", "", ""}},
    {"gta-v", "Grand Theft Auto V", {"GTA5.exe", "GTA5_Enhanced.exe", ""}},
    {"overwatch-2", "Overwatch 2", {"Overwatch.exe", "", ""}},
    {"rainbow-six-siege", "Rainbow Six Siege", {"RainbowSix.exe", "RainbowSix_Vulkan.exe", ""}},
    {"destiny-2", "Destiny 2", {"destiny2.exe", "", ""}},
    {"pubg", "PUBG: BATTLEGROUNDS", {"TslGame.exe", "", ""}},
    {"dead-by-daylight", "Dead by Daylight", {"DeadByDaylight-Win64-Shipping.exe", "", ""}},
    {"forza-horizon-5", "Forza Horizon 5", {"ForzaHorizon5.exe", "", ""}},
    {"roblox", "Roblox", {"RobloxPlayerBeta.exe", "", ""}}
}};

inline std::string asciiLower(std::string value)
{
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char ch) {
        return static_cast<char>(std::tolower(ch));
    });
    return value;
}

inline std::string_view fileNameOf(std::string_view path)
{
    const auto slash = path.find_last_of("\\/");
    return slash == std::string_view::npos ? path : path.substr(slash + 1);
}

inline const KnownGame *findKnownGameByProcess(std::string_view executableName)
{
    const std::string candidate = asciiLower(std::string(fileNameOf(executableName)));
    for (const auto &game : kKnownGames) {
        for (const auto processName : game.processNames) {
            if (processName.empty()) continue;
            if (asciiLower(std::string(processName)) == candidate) return &game;
        }
    }
    return nullptr;
}

inline bool isKnownGameId(std::string_view id)
{
    for (const auto &game : kKnownGames)
        if (game.id == id) return true;
    return false;
}

inline bool isAllowedPriority(std::string_view priority)
{
    return priority == "normal" || priority == "above_normal";
}

inline bool isValidExecutablePath(std::string_view path)
{
    if (path.size() < 5) return false;
    const std::string lower = asciiLower(std::string(path));
    if (lower.size() < 4 || lower.substr(lower.size() - 4) != ".exe") return false;
    if (path.find('\0') != std::string_view::npos) return false;
    const bool windowsDrivePath = path.size() >= 3 &&
        std::isalpha(static_cast<unsigned char>(path[0])) && path[1] == ':' &&
        (path[2] == '\\' || path[2] == '/');
    const bool uncPath = path.size() >= 3 && path[0] == '\\' && path[1] == '\\';
    const bool posixAbsolutePath = path[0] == '/';
    return windowsDrivePath || uncPath || posixAbsolutePath;
}

inline bool sameProcessIdentity(unsigned long pidA, unsigned long long createdA,
                                unsigned long pidB, unsigned long long createdB)
{
    return pidA != 0 && createdA != 0 && pidA == pidB && createdA == createdB;
}

inline bool shouldRestoreOwnedPowerPlan(bool ownsPlan, std::size_t activeGameCount)
{
    return ownsPlan && activeGameCount == 0;
}

} // namespace vx::gaming
