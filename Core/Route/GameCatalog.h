#pragma once
// Catálogo versionado de perfis de jogo (spec §4.3). Só contém o que está documentado.
// Os destinos são ENDPOINTS DE DIAGNÓSTICO: não são o servidor da próxima partida.
#include <cctype>
#include <string>
#include <vector>

namespace vx::route {

inline constexpr int kCatalogVersion = 1;
inline constexpr const char *kCatalogDate = "2026-12-21";

struct DiagEndpoint {
    std::string host;      // hostname publicado pelo fabricante
    std::string label;
    std::string region;
    std::string source;    // origem documental
};

struct GameProfile {
    std::string id;
    std::string name;
    std::vector<std::string> processNames;   // executáveis do JOGO (não do launcher)
    std::string launchUri;                   // protocolo oficial do launcher; vazio = só executável configurado
    std::string pathFragment;                // fragmento (minúsculas, '\\') que o caminho do processo tem de conter
    std::vector<DiagEndpoint> endpoints;
    std::string confidence;                  // grau de confiança do perfil
    std::string notes;
};

inline bool isValidHostname(const std::string &h)
{
    if (h.empty() || h.size() > 253 || h.front() == '.' || h.back() == '.' || h.front() == '-') return false;
    size_t label = 0;
    for (char c : h) {
        if (c == '.') { if (label == 0) return false; label = 0; continue; }
        if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '-')) return false;
        if (++label > 63) return false;
    }
    return label > 0;
}

inline bool isValidGameId(const std::string &id)
{
    if (id.empty() || id.size() > 32) return false;
    for (char c : id)
        if (!(std::islower(static_cast<unsigned char>(c)) || std::isdigit(static_cast<unsigned char>(c)) || c == '-' || c == '_')) return false;
    return true;
}

// Só nome de ficheiro .exe: letras, dígitos, ponto, '_' e '-'; nunca caminhos.
inline bool isValidProcessName(const std::string &n)
{
    if (n.size() < 5 || n.size() > 64) return false;
    const std::string ext = n.substr(n.size() - 4);
    std::string lower;
    for (char c : ext) lower.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    if (lower != ".exe") return false;
    for (char c : n)
        if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '_' || c == '-')) return false;
    return true;
}

inline bool isAllowedLaunchUri(const std::string &uri)
{
    // Lista fechada de esquemas de launchers oficiais; nunca execução de comandos.
    static const char *const prefixes[] = {"com.epicgames.launcher://apps/"};
    for (const char *p : prefixes)
        if (uri.rfind(p, 0) == 0) {
            for (char c : uri)
                if (c == ' ' || c == '"' || c == '\'' || c == '`' || c == '<' || c == '>' || c == '|' || c == '^') return false;
            return true;
        }
    return false;
}

inline const std::vector<GameProfile> &builtinGames()
{
    static const std::vector<GameProfile> games = {
        {"fortnite", "Fortnite",
         {"FortniteClient-Win64-Shipping.exe"},
         "com.epicgames.launcher://apps/fn%3A4fe75bbc5a674f4f9b356b5c90567da5%3AFortnite?action=launch&silent=true",
         "\\fortnitegame\\binaries\\win64\\",
         {{"ping-gb.ds.on.epicgames.com", "Reino Unido", "EU-GB", "Epic Games — latência e sub-regiões (suporte oficial)"},
          {"ping-fr.ds.on.epicgames.com", "França", "EU-FR", "Epic Games — latência e sub-regiões (suporte oficial)"},
          {"ping-de.ds.on.epicgames.com", "Alemanha", "EU-DE", "Epic Games — latência e sub-regiões (suporte oficial)"}},
         "Endpoints de diagnóstico publicados; servidor real da sessão só se observável por TCP.",
         "Estes endpoints são destinos de teste por sub-região, não o servidor da próxima partida."}
    };
    return games;
}

inline const GameProfile *findGame(const std::string &id)
{
    for (const auto &g : builtinGames())
        if (g.id == id) return &g;
    return nullptr;
}

// O caminho do executável tem de conter o fragmento do perfil (evita confundir processos com o mesmo nome).
inline bool pathMatchesGame(const GameProfile &g, const std::string &fullPath)
{
    if (g.pathFragment.empty()) return true;
    std::string p;
    for (char c : fullPath) p.push_back(c == '/' ? '\\' : static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    return p.find(g.pathFragment) != std::string::npos;
}

inline bool processBelongsToGame(const GameProfile &g, const std::string &exeName)
{
    auto lower = [](std::string s) { for (auto &c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return s; };
    const std::string n = lower(exeName);
    for (const auto &p : g.processNames)
        if (lower(p) == n) return true;
    return false;
}

} // namespace vx::route
