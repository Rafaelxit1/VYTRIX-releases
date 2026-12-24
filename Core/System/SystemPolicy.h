#pragma once

#include <array>
#include <string_view>

namespace vytrix::system {

struct TaskPolicy {
    std::string_view id;
    std::string_view title;
    std::string_view description;
    std::string_view path;
    std::string_view risk;
};

// Apenas tarefas de telemetria/compatibilidade conhecidas. Não se enumeram nem
// alteram tarefas arbitrárias do sistema.
inline constexpr std::array<TaskPolicy, 4> kManagedTasks{{
    {"appcompat.appraiser", "Microsoft Compatibility Appraiser",
     "Recolhe dados de compatibilidade de aplicações e do Windows.",
     "\\Microsoft\\Windows\\Application Experience\\Microsoft Compatibility Appraiser", "medium"},
    {"appcompat.programdata", "ProgramDataUpdater",
     "Atualiza dados usados pela avaliação de compatibilidade.",
     "\\Microsoft\\Windows\\Application Experience\\ProgramDataUpdater", "medium"},
    {"ceip.consolidator", "Consolidator",
     "Tarefa do Programa de Melhoramento da Experiência do Cliente.",
     "\\Microsoft\\Windows\\Customer Experience Improvement Program\\Consolidator", "safe"},
    {"ceip.usbceip", "UsbCeip",
     "Recolhe dados de utilização relacionados com dispositivos USB para o CEIP.",
     "\\Microsoft\\Windows\\Customer Experience Improvement Program\\UsbCeip", "safe"}
}};

inline constexpr const TaskPolicy *findTask(std::string_view id)
{
    for (const auto &item : kManagedTasks)
        if (item.id == id) return &item;
    return nullptr;
}

} // namespace vytrix::system
