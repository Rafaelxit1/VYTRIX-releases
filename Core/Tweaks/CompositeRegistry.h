#pragma once

#include "RegistryTypes.h"

// Encaminha cada chave para o backend certo (registo do Windows ou perfil NVIDIA).
// O motor não precisa de saber a diferença: snapshot, verificação e reversão são iguais.
class CompositeRegistry : public vx::IRegistry
{
public:
    CompositeRegistry(vx::IRegistry &windows, vx::IRegistry &nvidia) : m_win(windows), m_nv(nvidia) {}

    bool read(const vx::RegKey &k, std::optional<vx::RegValue> &out, std::string &err) override
    { return pick(k).read(k, out, err); }
    bool write(const vx::RegKey &k, const vx::RegValue &v, std::string &err) override
    { return pick(k).write(k, v, err); }
    bool remove(const vx::RegKey &k, std::string &err) override
    { return pick(k).remove(k, err); }

private:
    vx::IRegistry &pick(const vx::RegKey &k) { return k.hive == vx::Hive::NvDrs ? m_nv : m_win; }
    vx::IRegistry &m_win;
    vx::IRegistry &m_nv;
};
