#include "GameLibraryPolicy.h"

#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

int main()
{
    using namespace vytrix::games;
    int failures = 0, checks = 0;
    const auto check = [&](bool ok, const char *name) {
        ++checks;
        if (!ok) { ++failures; std::cerr << "FAIL: " << name << '\n'; }
    };

    const std::string vdf = R"(
"libraryfolders"
{
    "0" { "path" "C:\\Program Files (x86)\\Steam" }
    "1" { "path" "D:\\SteamLibrary" }
}
)";
    const auto libraries = parseSteamLibraryFolders(vdf);
    check(libraries.size() == 2, "libraryfolders.vdf devolve duas bibliotecas");
    check(libraries[0].find("Steam") != std::string::npos, "primeira biblioteca Steam");
    check(libraries[1] == "D:\\SteamLibrary", "segunda biblioteca com caminho escapado");

    DiscoveredGame steam;
    const std::string acf = R"(
"AppState"
{
    "appid" "730"
    "name" "Counter-Strike 2"
    "installdir" "Counter-Strike Global Offensive"
}
)";
    check(parseSteamAppManifest(acf, &steam), "appmanifest ACF é aceite");
    check(steam.id == "steam:730" && steam.name == "Counter-Strike 2", "Steam appid e nome");
    check(steam.installDir == "Counter-Strike Global Offensive", "installdir Steam");

    DiscoveredGame epic;
    const std::string item = R"({
        "DisplayName": "Fortnite",
        "InstallLocation": "C:\\Program Files\\Epic Games\\Fortnite",
        "LaunchExecutable": "FortniteGame/Binaries/Win64/FortniteClient-Win64-Shipping.exe",
        "AppName": "Fortnite"
    })";
    check(parseEpicManifest(item, &epic), "manifesto Epic é aceite");
    check(epic.id == "epic:Fortnite" && epic.name == "Fortnite", "Epic id e nome");
    check(epic.executable.find("FortniteClient-Win64-Shipping.exe") != std::string::npos, "executável Epic resolvido");

    const auto riot = parseRiotInstalls(R"({ "valorant": "C:\\Riot Games\\VALORANT", "league_of_legends": "C:\\Riot Games\\League of Legends" })");
    check(riot.size() == 2, "Riot detecta VALORANT e League");
    check(riot[0].id == "riot:valorant", "id Riot VALORANT");

    const auto covers = steamCoverCandidates("C:/Steam", "730");
    check(covers.front().find("730_library_600x900.jpg") != std::string::npos, "capa Steam 600x900 primeiro");
    check(covers.back().find("header.jpg") != std::string::npos, "header.jpg como fallback");
    auto exists = [](const std::string &path) { return path.find("header.jpg") != std::string::npos; };
    check(firstExistingPath(covers, exists).find("header.jpg") != std::string::npos, "fallback de capa usa o primeiro ficheiro existente");
    check(firstExistingPath(covers, [](const std::string &) { return false; }).empty(), "sem capa devolve vazio");

    auto favs = toggleFavorite({}, "steam:730");
    check(isFavoriteId("steam:730", favs), "favorito adicionado");
    favs = toggleFavorite(favs, "steam:730");
    check(!isFavoriteId("steam:730", favs), "favorito removido");

    DiscoveredGame direct = epic;
    const auto directPlan = buildBackgroundLaunch(direct, "C:\\Steam\\steam.exe", "C:\\Epic\\EpicGamesLauncher.exe", "");
    check(directPlan.valid && directPlan.program.find("FortniteClient-Win64-Shipping.exe") != std::string::npos,
          "arranque directo do executável quando é seguro");
    check(directPlan.hideLauncher, "launcher fica em segundo plano");

    DiscoveredGame steamOnly = steam;
    const auto steamPlan = buildBackgroundLaunch(steamOnly, "C:\\Steam\\steam.exe", "", "");
    check(steamPlan.valid && steamPlan.arguments.size() == 3 && steamPlan.arguments[1] == "-applaunch",
          "Steam usa -silent -applaunch");

    std::cout << checks << " checks, " << failures << " failures\n";
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
