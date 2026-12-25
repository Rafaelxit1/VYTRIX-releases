#pragma once

#include "ServiceProtocol.h"

#include <array>
#include <string_view>

namespace vytrix::service {

// Só para migrar o ledger V2 (IDs 0..6 → nomes). Já NÃO limita os serviços geridos:
// a descoberta é dinâmica (ver ServiceClassifier.h / ServiceInspector).
inline constexpr std::array<std::string_view, 7> kLegacyServiceNames{{
    "DiagTrack", "dmwappushservice", "MapsBroker", "Fax", "RetailDemo", "SysMain", "WSearch"
}};

struct TaskEntry {
    std::string_view path;
};

inline constexpr std::array<TaskEntry, 4> kTasks{{
    {"\\Microsoft\\Windows\\Application Experience\\Microsoft Compatibility Appraiser"},
    {"\\Microsoft\\Windows\\Application Experience\\ProgramDataUpdater"},
    {"\\Microsoft\\Windows\\Customer Experience Improvement Program\\Consolidator"},
    {"\\Microsoft\\Windows\\Customer Experience Improvement Program\\UsbCeip"}
}};


struct GamePerfEntry {
    std::string_view executable;
    std::string_view displayName;
};

// Lista fechada: o serviço SYSTEM nunca recebe nomes de executáveis fornecidos pelo cliente.
inline constexpr std::array<GamePerfEntry, kGamePerfTargetCount> kGamePerfTargets{{
    {"FortniteClient-Win64-Shipping.exe", "Fortnite"},
    {"FortniteClient-Win64-Shipping_EAC_EOS.exe", "Fortnite (EAC/EOS)"},
    {"VALORANT-Win64-Shipping.exe", "VALORANT"},
    {"cs2.exe", "Counter-Strike 2"},
    {"GTA5.exe", "Grand Theft Auto V"},
    {"r5apex.exe", "Apex Legends"},
    {"RocketLeague.exe", "Rocket League"},
    {"Overwatch.exe", "Overwatch 2"},
    {"RobloxPlayerBeta.exe", "Roblox"},
    {"League of Legends.exe", "League of Legends"},
    {"RainbowSix.exe", "Rainbow Six Siege"},
    {"Destiny2.exe", "Destiny 2"},
    {"Minecraft.Windows.exe", "Minecraft for Windows"}
}};

} // namespace vytrix::service
