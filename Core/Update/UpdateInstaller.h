#pragma once
// Substituição transacional dos ficheiros da instalação, com rollback.
// Sem Qt: usado pelo VYTRIXUpdater.exe e testável em qualquer plataforma.
//
// Estratégia (funciona com executáveis/DLLs em uso, porque o Windows permite RENOMEAR
// ficheiros carregados, mas não apagá-los nem sobrescrevê-los):
//   1. stage():  grava cada ficheiro novo como  <destino>.vytrix-new  (nada muda ainda);
//   2. swap():   <destino> -> <destino>.vytrix-old  e  <destino>.vytrix-new -> <destino>;
//   3. commit(): apaga os .vytrix-old (a cópia de segurança) depois de tudo confirmado;
//      rollback(): repõe os .vytrix-old e remove o que foi instalado.
// Nunca apaga ficheiros que não pertençam ao pacote (dados e definições ficam intactos).
#include "ZipPackage.h"

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace vytrix::update {

using LogFn = std::function<void(const std::string &)>;
// Ponto de injeção de falhas para testes: devolve true para simular falha na etapa/ficheiro.
using FaultFn = std::function<bool(const char *stage, const std::string &file)>;

class InstallTransaction
{
public:
    InstallTransaction(std::filesystem::path installDir, LogFn log = {}, FaultFn fault = {});

    bool stage(const ZipPackage &package);   // etapa 1 (falha => nada foi alterado)
    bool swap();                             // etapa 2 (falha => já fez rollback)
    bool verify(const ZipPackage &package);  // tamanhos dos ficheiros instalados
    void commit();                           // etapa 3
    bool rollback();                         // repõe tudo; true se tudo reposto

    const std::string &error() const { return m_error; }
    std::size_t replacedCount() const { return m_journal.size(); }

    // Remove restos (.vytrix-old / .vytrix-new) de uma atualização anterior.
    static std::size_t cleanLeftovers(const std::filesystem::path &installDir, const LogFn &log = {});

private:
    struct Item { std::string rel; bool hadOriginal = false; bool swapped = false; std::uint64_t size = 0; };

    std::filesystem::path pathOf(const std::string &rel) const;
    void discardStaged();

    std::filesystem::path m_dir;
    LogFn m_log;
    FaultFn m_fault;
    std::vector<Item> m_journal;
    std::string m_error;
    bool m_staged = false, m_swapped = false, m_done = false;
};

} // namespace vytrix::update
