#pragma once

#include "RegistryTypes.h"

// Perfil global do driver NVIDIA (NVAPI / DRS): energia, latência, V-Sync, cache de shaders.
// Usa o SDK oficial da NVIDIA (MIT). Não injeta nada em jogos, por isso é compatível com anti-cheat.
// Chave: hive = NvDrs, path = "base", name = id do setting em hexadecimal.
// Só compila com o SDK (Windows 64 bits); caso contrário devolve sempre erro claro.
class NvDrsRegistry : public vx::IRegistry
{
public:
    bool read(const vx::RegKey &key, std::optional<vx::RegValue> &out, std::string &err) override;
    bool write(const vx::RegKey &key, const vx::RegValue &value, std::string &err) override;
    bool remove(const vx::RegKey &key, std::string &err) override;
};
