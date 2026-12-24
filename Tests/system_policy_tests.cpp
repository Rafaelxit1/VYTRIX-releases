#include <cstdio>
#include <string_view>

#include "SystemPolicy.h"

using namespace vytrix::system;

int main()
{
    int failures = 0;
    int checks = 0;
    const auto check = [&](bool condition, const char *description) {
        ++checks;
        if (!condition) {
            ++failures;
            std::printf("FALHOU: %s\n", description);
        }
    };

    check(findTask("ceip.consolidator") != nullptr, "CEIP Consolidator permitido");
    check(findTask("appcompat.appraiser") != nullptr, "Compatibility Appraiser permitido");
    check(findTask("\\Microsoft\\Windows\\UpdateOrchestrator\\Reboot") == nullptr,
          "tarefas de Update/Reboot não estão no catálogo");
    check(findTask("arbitrary.task") == nullptr, "tarefas arbitrárias rejeitadas");

    std::printf("%d verificações, %d falhas\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
