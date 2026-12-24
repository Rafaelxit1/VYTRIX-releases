#pragma once
// Leitura segura do pacote de atualização (.zip em memória). Sem Qt e sem Windows:
// partilhado pela aplicação, pelo VYTRIXUpdater.exe e pelos testes.
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace vytrix::update {

struct ZipLimits
{
    std::size_t maxEntries = 4000;
    std::uint64_t maxEntryBytes = 600ull * 1024 * 1024;
    std::uint64_t maxTotalBytes = 1536ull * 1024 * 1024;
    std::uint64_t maxRatio = 2000;            // descompactado / compactado (entradas > 1 MiB)
};

struct ZipFileEntry
{
    std::string name;          // caminho relativo validado, com '/'
    std::uint64_t size = 0;    // tamanho descompactado
    std::uint32_t index = 0;
};

// Regras de caminho: relativo, sem "..", sem ':', sem '\\', sem nomes reservados do Windows,
// sem espaços/pontos finais e sem os sufixos temporários do instalador.
bool isSafeRelativePath(const std::string &name, std::string *why = nullptr);

// Um .exe/.dll PE de 64 bits (x64)?
bool isPeX64(const unsigned char *data, std::size_t size);

class ZipPackage
{
public:
    ZipPackage();
    ~ZipPackage();
    ZipPackage(const ZipPackage &) = delete;
    ZipPackage &operator=(const ZipPackage &) = delete;

    // Mantém uma referência ao buffer (que tem de sobreviver ao objeto).
    // Valida todas as entradas. 'required' = ficheiros obrigatórios na raiz do pacote
    // (comparação sem distinguir maiúsculas); os .exe/.dll obrigatórios têm de ser x64.
    bool open(const unsigned char *data, std::size_t size,
              const std::vector<std::string> &required, const ZipLimits &limits = {});

    const std::string &error() const { return m_error; }
    const std::vector<ZipFileEntry> &files() const { return m_files; }
    std::uint64_t totalBytes() const { return m_total; }

    // Descompacta uma entrada (CRC verificado) e confirma o tamanho declarado.
    bool extract(const ZipFileEntry &entry, std::vector<unsigned char> *out, std::string *error) const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
    std::vector<ZipFileEntry> m_files;
    std::uint64_t m_total = 0;
    std::string m_error;
};

std::string toLowerAscii(std::string s);

} // namespace vytrix::update
