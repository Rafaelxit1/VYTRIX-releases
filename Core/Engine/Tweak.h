#pragma once

#include <string>
#include <vector>

#include "RegistryTypes.h"

namespace vx {

enum class Risk { Safe, Medium, Expert };  // 🟢 🟡 🔴

struct RegOp {
    RegKey key;
    RegValue target;
};

// Pré-condições: o tweak só aparece/aplica-se se o PC cumprir.
struct Requirements {
    std::string gpu;      // "" = qualquer | "nvidia" | "amd" | "intel"
    std::string laptop;   // "" = qualquer | "yes" | "no"
    int minBuild = 0;     // build mínima do Windows (ex.: 19045 = 10 22H2, 22000 = Win11)
};

// O que o Smart Scan sabe sobre este PC.
struct HwProfile {
    bool nvidia = false;
    bool amd = false;
    bool intelGpu = false;
    bool laptop = false;
    int build = 0;
};

struct TweakDef {
    std::string id;
    std::string category;
    std::string title;
    std::string description;
    std::string note;        // efeito esperado / avisos honestos
    Risk risk = Risk::Safe;
    char evidence = 'C';     // A medido | B documentado | C comunidade
    std::vector<std::string> impacts;  // fps, frametime, latency, input, boot, disk, privacy, battery
    std::vector<std::string> sources;  // links
    Requirements needs;
    bool reboot = false;     // só faz efeito depois de reiniciar / novo login
    std::vector<RegOp> ops;

    bool needsAdmin() const {
        for (const auto &op : ops)
            if (op.key.hive != Hive::HKCU) return true;  // HKLM e perfil NVIDIA precisam de admin
        return false;
    }
};

// Diz se o tweak se aplica a este PC. Se não, "why" explica (em português).
inline bool applies(const TweakDef &d, const HwProfile &hw, std::string *why = nullptr)
{
    auto no = [&](const char *msg) { if (why) *why = msg; return false; };
    const auto &r = d.needs;
    if (r.gpu == "nvidia" && !hw.nvidia) return no("Precisa de uma placa gráfica NVIDIA.");
    if (r.gpu == "amd" && !hw.amd) return no("Precisa de uma placa gráfica AMD.");
    if (r.gpu == "intel" && !hw.intelGpu) return no("Precisa de gráficos Intel.");
    if (r.laptop == "yes" && !hw.laptop) return no("Só faz sentido em portáteis.");
    if (r.laptop == "no" && hw.laptop) return no("Não recomendado em portáteis (bateria).");
    if (r.minBuild > 0 && hw.build > 0 && hw.build < r.minBuild) return no("Precisa de uma versão mais recente do Windows.");
    return true;
}

} // namespace vx
