#pragma once

#include "RegistryTypes.h"

// Acesso real ao registo do Windows (vista de 64 bits). Sem cmd, sem reg.exe: API nativa.
// Fora do Windows devolve sempre erro (só existe para o projeto compilar noutros sistemas).
class WinRegistry : public vx::IRegistry
{
public:
    bool read(const vx::RegKey &key, std::optional<vx::RegValue> &out, std::string &err) override;
    bool write(const vx::RegKey &key, const vx::RegValue &value, std::string &err) override;
    bool remove(const vx::RegKey &key, std::string &err) override;
};
