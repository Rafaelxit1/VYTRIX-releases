#pragma once
// Parsers e regras da biblioteca de jogos: Steam, Epic, Riot, capas, favoritos e arranque em segundo plano.
#include <algorithm>
#include <cctype>
#include <string>
#include <string_view>
#include <vector>

namespace vytrix::games {

struct DiscoveredGame {
    std::string id;
    std::string name;
    std::string launcher;     // steam | epic | riot | manual
    std::string installDir;
    std::string executable;   // caminho absoluto do jogo, se conhecido
    std::string launchId;     // appid Steam, AppName Epic, produto Riot
    std::string coverPath;
};

inline std::string asciiLower(std::string value)
{
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return value;
}

inline std::string trimCopy(std::string_view value)
{
    size_t begin = 0, end = value.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(value[begin]))) ++begin;
    while (end > begin && std::isspace(static_cast<unsigned char>(value[end - 1]))) --end;
    return std::string(value.substr(begin, end - begin));
}

inline std::string unescapeVdf(std::string_view value)
{
    std::string out;
    for (size_t i = 0; i < value.size(); ++i) {
        if (value[i] == '\\' && i + 1 < value.size()) {
            out.push_back(value[i + 1]);
            ++i;
        } else {
            out.push_back(value[i]);
        }
    }
    return out;
}

inline std::vector<std::string> vdfQuotedTokens(std::string_view text)
{
    std::vector<std::string> tokens;
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] != '"') continue;
        std::string token;
        ++i;
        while (i < text.size() && text[i] != '"') {
            if (text[i] == '\\' && i + 1 < text.size()) {
                token.push_back(text[i + 1]);
                i += 2;
                continue;
            }
            token.push_back(text[i]);
            ++i;
        }
        tokens.push_back(token);
    }
    return tokens;
}

inline std::string vdfValue(std::string_view text, std::string_view key)
{
    const auto tokens = vdfQuotedTokens(text);
    const std::string want = asciiLower(std::string(key));
    for (size_t i = 0; i + 1 < tokens.size(); ++i) {
        if (asciiLower(tokens[i]) == want) return tokens[i + 1];
    }
    return {};
}

inline std::vector<std::string> parseSteamLibraryFolders(std::string_view vdf)
{
    std::vector<std::string> paths;
    const auto tokens = vdfQuotedTokens(vdf);
    for (size_t i = 0; i + 1 < tokens.size(); ++i) {
        if (asciiLower(tokens[i]) != "path") continue;
        const std::string path = tokens[i + 1];
        if (path.empty()) continue;
        if (std::find(paths.begin(), paths.end(), path) == paths.end())
            paths.push_back(path);
    }
    return paths;
}

inline bool parseSteamAppManifest(std::string_view acf, DiscoveredGame *out)
{
    if (!out) return false;
    const std::string appid = vdfValue(acf, "appid");
    const std::string name = vdfValue(acf, "name");
    const std::string installdir = vdfValue(acf, "installdir");
    if (appid.empty() || name.empty()) return false;
    out->id = "steam:" + appid;
    out->name = name;
    out->launcher = "steam";
    out->launchId = appid;
    out->installDir = installdir;
    return true;
}

inline std::string jsonStringField(std::string_view json, std::string_view key)
{
    const std::string needle = "\"" + std::string(key) + "\"";
    const auto pos = json.find(needle);
    if (pos == std::string_view::npos) return {};
    auto colon = json.find(':', pos + needle.size());
    if (colon == std::string_view::npos) return {};
    auto quote = json.find('"', colon + 1);
    if (quote == std::string_view::npos) return {};
    std::string value;
    for (size_t i = quote + 1; i < json.size(); ++i) {
        if (json[i] == '\\' && i + 1 < json.size()) {
            value.push_back(json[i + 1]);
            ++i;
            continue;
        }
        if (json[i] == '"') break;
        value.push_back(json[i]);
    }
    return value;
}

inline bool parseEpicManifest(std::string_view json, DiscoveredGame *out)
{
    if (!out) return false;
    const std::string name = jsonStringField(json, "DisplayName");
    const std::string install = jsonStringField(json, "InstallLocation");
    const std::string exe = jsonStringField(json, "LaunchExecutable");
    const std::string app = jsonStringField(json, "AppName");
    if (name.empty() || install.empty()) return false;
    if (asciiLower(name).find("epic games launcher") != std::string::npos) return false;
    out->id = "epic:" + (app.empty() ? name : app);
    out->name = name;
    out->launcher = "epic";
    out->installDir = install;
    out->launchId = app;
    if (!exe.empty()) {
        const bool absolute = exe.size() >= 2 && (exe[1] == ':' || exe[0] == '/' || exe[0] == '\\');
        out->executable = absolute ? exe : (install + "\\" + exe);
    }
    return true;
}

inline std::vector<DiscoveredGame> parseRiotInstalls(std::string_view json)
{
    std::vector<DiscoveredGame> games;
    const std::string lower = asciiLower(std::string(json));
    auto add = [&](const char *id, const char *name, const char *exeHint) {
        DiscoveredGame game;
        game.id = std::string("riot:") + id;
        game.name = name;
        game.launcher = "riot";
        game.launchId = id;
        game.executable = exeHint;
        games.push_back(game);
    };
    if (lower.find("valorant") != std::string::npos)
        add("valorant", "VALORANT", "VALORANT-Win64-Shipping.exe");
    if (lower.find("league of legends") != std::string::npos || lower.find("league_of_legends") != std::string::npos)
        add("league", "League of Legends", "League of Legends.exe");
    return games;
}

inline std::vector<std::string> steamCoverCandidates(std::string_view steamRoot, std::string_view appId)
{
    const std::string root(steamRoot);
    const std::string id(appId);
    return {
        root + "/appcache/librarycache/" + id + "_library_600x900.jpg",
        root + "/appcache/librarycache/" + id + "_library_600x900.png",
        root + "/appcache/librarycache/" + id + "/library_600x900.jpg",
        root + "/appcache/librarycache/" + id + "_header.jpg",
        root + "/appcache/librarycache/" + id + "_header.png",
        root + "/appcache/librarycache/" + id + "/header.jpg"
    };
}

inline std::string firstExistingPath(const std::vector<std::string> &candidates,
                                     bool (*exists)(const std::string &))
{
    for (const auto &path : candidates)
        if (exists && exists(path)) return path;
    return {};
}

inline bool isFavoriteId(std::string_view id, const std::vector<std::string> &favorites)
{
    for (const auto &item : favorites)
        if (item == id) return true;
    return false;
}

inline std::vector<std::string> toggleFavorite(std::vector<std::string> favorites, std::string_view id)
{
    const auto it = std::find(favorites.begin(), favorites.end(), std::string(id));
    if (it == favorites.end()) favorites.emplace_back(id);
    else favorites.erase(it);
    return favorites;
}

struct LaunchPlan {
    std::string program;
    std::vector<std::string> arguments;
    std::string workingDir;
    bool hideLauncher = true;
    bool valid = false;
};

inline LaunchPlan buildBackgroundLaunch(const DiscoveredGame &game, std::string_view steamExe,
                                        std::string_view epicLauncher, std::string_view riotClient)
{
    LaunchPlan plan;
    plan.hideLauncher = true;
    if (!game.executable.empty()) {
        plan.program = game.executable;
        const auto slash = game.executable.find_last_of("\\/");
        plan.workingDir = slash == std::string::npos ? std::string() : game.executable.substr(0, slash);
        plan.valid = true;
        return plan;
    }
    if (game.launcher == "steam" && !steamExe.empty() && !game.launchId.empty()) {
        plan.program = std::string(steamExe);
        plan.arguments = {"-silent", "-applaunch", game.launchId};
        plan.valid = true;
        return plan;
    }
    if (game.launcher == "epic" && !epicLauncher.empty() && !game.launchId.empty()) {
        plan.program = std::string(epicLauncher);
        plan.arguments = {
            "-silent",
            "-launch",
            "com.epicgames.launcher://apps/" + game.launchId + "?action=launch&silent=true"
        };
        plan.valid = true;
        return plan;
    }
    if (game.launcher == "riot" && !riotClient.empty()) {
        plan.program = std::string(riotClient);
        plan.arguments = {"--launch-product=" + game.launchId, "--launch-patchline=live"};
        plan.valid = true;
        return plan;
    }
    return plan;
}

} // namespace vytrix::games
