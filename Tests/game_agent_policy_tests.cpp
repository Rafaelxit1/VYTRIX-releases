#include "GameAgentPolicy.h"

#include <cstdio>

int main()
{
    int checks = 0;
    int failures = 0;
    const auto check = [&](bool condition, const char *description) {
        ++checks;
        if (!condition) {
            ++failures;
            std::printf("FALHOU: %s\n", description);
        }
    };

    using namespace vx::gaming;
    check(findKnownGameByProcess("FortniteClient-Win64-Shipping.exe") != nullptr,
          "Fortnite é reconhecido pelo executável real");
    check(findKnownGameByProcess("C:\\Games\\CS2.EXE") != nullptr,
          "reconhecimento ignora maiúsculas e aceita caminho completo");
    check(findKnownGameByProcess("VALORANT-Win64-Shipping.exe") != nullptr,
          "VALORANT é reconhecido");
    check(findKnownGameByProcess("GTA5_Enhanced.exe") != nullptr,
          "GTA V Enhanced é reconhecido");
    check(findKnownGameByProcess("EpicGamesLauncher.exe") == nullptr,
          "launchers não são tratados como jogos");
    check(findKnownGameByProcess("EasyAntiCheat.exe") == nullptr,
          "serviços de anti-cheat não são tratados como jogos");
    check(findKnownGameByProcess("CrashReportClient.exe") == nullptr,
          "relatórios de crash não são tratados como jogos");
    check(isKnownGameId("fortnite"), "ID de jogo incorporado é reconhecido");
    check(!isKnownGameId("unknown-game"), "ID de jogo desconhecido é rejeitado");
    check(isAllowedPriority("normal"), "prioridade normal é permitida");
    check(isAllowedPriority("above_normal"), "prioridade acima do normal é permitida");
    check(!isAllowedPriority("high"), "prioridade alta é bloqueada");
    check(!isAllowedPriority("realtime"), "prioridade tempo real é bloqueada");
    check(isValidExecutablePath("C:\\Games\\Example.exe"), "caminho absoluto EXE é aceite pela política");
    check(!isValidExecutablePath("Example.exe"), "nome sem caminho absoluto é rejeitado pela política");
    check(!isValidExecutablePath("Games\\Example.exe"), "caminho relativo é rejeitado pela política");
    check(isValidExecutablePath("\\\\server\\share\\Example.exe"), "caminho UNC absoluto é aceite");
    check(!isValidExecutablePath("C:\\Games\\Example.dll"), "DLL não é aceite como jogo");
    check(sameProcessIdentity(100, 1234, 100, 1234), "identidade de processo igual é reconhecida");
    check(!sameProcessIdentity(100, 1234, 100, 1235), "reutilização de PID é detectada pelo instante de criação");
    check(!sameProcessIdentity(100, 1234, 101, 1234), "PID diferente nunca é a mesma identidade");
    check(shouldRestoreOwnedPowerPlan(true, 0), "plano próprio é restaurado sem jogos activos");
    check(!shouldRestoreOwnedPowerPlan(true, 1), "plano próprio mantém-se enquanto existir um jogo activo");
    check(!shouldRestoreOwnedPowerPlan(false, 0), "plano que não pertence ao Game Agent não é restaurado");

    std::printf("%d verificações, %d falhas\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
