#include <cstdio>
#include "Core/System/Service/ServicePolicy.h"

using namespace vytrix::service;

int main()
{
    int checks = 0;
    int failures = 0;
    const auto check = [&](bool ok, const char *label) {
        ++checks;
        if (!ok) { ++failures; std::printf("FALHOU: %s\n", label); }
    };

    check(kGamePerfTargets.size() == kGamePerfTargetCount, "catálogo Expert com tamanho fixo");
    bool allNamesPresent = true;
    for (const auto &entry : kGamePerfTargets)
        allNamesPresent = allNamesPresent && !entry.executable.empty() && !entry.displayName.empty();
    check(allNamesPresent, "cada alvo tem executável e nome visível");
    check(kGamePerfTargets[0].executable == "FortniteClient-Win64-Shipping.exe", "Fortnite presente na allowlist");

    Request request{};
    request.action = static_cast<std::uint32_t>(Action::SetGamePerfPriority);
    request.resourceId = static_cast<std::uint32_t>(GamePerfTargetId::Fortnite);
    request.value = kIfeoAboveNormalValue;
    check(!validate(request), "aplicar PerfOptions retirado (so restauro)");

    request.resourceId = 999;
    check(!validate(request), "alvo arbitrário bloqueado");
    request.resourceId = static_cast<std::uint32_t>(GamePerfTargetId::Fortnite);
    request.value = 4;
    check(!validate(request), "prioridade tempo real bloqueada");
    request.value = 3;
    check(!validate(request), "prioridade alta bloqueada");
    request.value = kIfeoAboveNormalValue;
    request.flags = 1;
    check(!validate(request), "flags desconhecidas bloqueadas");

    request = {};
    request.action = static_cast<std::uint32_t>(Action::RestoreGamePerfPriority);
    request.resourceId = static_cast<std::uint32_t>(GamePerfTargetId::Fortnite);
    check(validate(request), "restauro de alvo conhecido permitido");
    request.resourceId = 999;
    check(!validate(request), "restauro de alvo arbitrário bloqueado");

    std::printf("%d verificações, %d falhas\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
