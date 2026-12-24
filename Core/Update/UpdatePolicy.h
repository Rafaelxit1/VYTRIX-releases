#pragma once
// Regras partilhadas entre a aplicação e o VYTRIXUpdater.exe.
#include <string>
#include <vector>

namespace vytrix::update {

// Ficheiros que têm de existir na raiz de um pacote de atualização válido
// (os .exe/.dll têm de ser x64).
inline const std::vector<std::string> &requiredPackageFiles()
{
    static const std::vector<std::string> files = {"VYTRIX.exe", "VytrixService.exe", "VytrixRecovery.exe",
                                                    "VYTRIXUpdater.exe", "Qt6Core.dll"};
    return files;
}


} // namespace vytrix::update
