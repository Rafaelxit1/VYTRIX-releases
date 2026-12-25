#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <utility>

// Tipos do motor de tweaks. Este código NÃO depende do Qt nem do Windows,
// por isso pode ser testado em qualquer sistema (ver Tests/).
namespace vx {

// HKCU/HKLM = registo do Windows. NvDrs = perfil global do driver NVIDIA (NVAPI):
// path = "base", name = id do setting em hexadecimal (ex.: "1057EB71").
enum class Hive { HKCU, HKLM, NvDrs };
enum class RegType { Dword, Qword, String };

struct RegValue {
    RegType type = RegType::Dword;
    uint64_t number = 0;   // Dword / Qword
    std::string text;      // String (UTF-8)

    static RegValue dword(uint32_t v) { return {RegType::Dword, v, {}}; }
    static RegValue qword(uint64_t v) { return {RegType::Qword, v, {}}; }
    static RegValue str(std::string s) { return {RegType::String, 0, std::move(s)}; }

    bool operator==(const RegValue &o) const {
        if (type != o.type) return false;
        return type == RegType::String ? text == o.text : number == o.number;
    }
    bool operator!=(const RegValue &o) const { return !(*this == o); }
};

struct RegKey {
    Hive hive = Hive::HKCU;
    std::string path;  // ex.: "System\\GameConfigStore"
    std::string name;  // nome do valor

    bool operator==(const RegKey &o) const {
        return hive == o.hive && path == o.path && name == o.name;
    }
};

// Acesso ao registo. No Windows é WinRegistry; nos testes é um registo falso.
class IRegistry {
public:
    virtual ~IRegistry() = default;
    // Lê o valor. Devolve false só em erro real (ex.: acesso negado).
    // Se o valor não existir devolve true e out fica vazio.
    virtual bool read(const RegKey &key, std::optional<RegValue> &out, std::string &err) = 0;
    // Escreve (cria a chave se não existir).
    virtual bool write(const RegKey &key, const RegValue &value, std::string &err) = 0;
    // Apaga o valor. Se já não existir conta como sucesso.
    virtual bool remove(const RegKey &key, std::string &err) = 0;
};

} // namespace vx
