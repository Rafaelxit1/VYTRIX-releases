#include "UpdateInstaller.h"

#include <fstream>
#include <system_error>

namespace fs = std::filesystem;

namespace vytrix::update {

namespace {
constexpr const char *kNew = ".vytrix-new";
constexpr const char *kOld = ".vytrix-old";
}

InstallTransaction::InstallTransaction(fs::path installDir, LogFn log, FaultFn fault)
    : m_dir(std::move(installDir)), m_log(std::move(log)), m_fault(std::move(fault))
{
}

fs::path InstallTransaction::pathOf(const std::string &rel) const
{
    return m_dir / fs::path(rel);   // 'rel' já passou por isSafeRelativePath
}

void InstallTransaction::discardStaged()
{
    for (const auto &item : m_journal) {
        std::error_code ec;
        fs::remove(pathOf(item.rel).string() + kNew, ec);
    }
}

bool InstallTransaction::stage(const ZipPackage &package)
{
    if (m_staged) { m_error = "Etapa já executada."; return false; }
    m_journal.clear();
    for (const auto &entry : package.files()) {
        Item item;
        item.rel = entry.name;
        item.size = entry.size;
        m_journal.push_back(item);   // registado antes, para o descarte apanhar escritas parciais

        const fs::path dest = pathOf(entry.name);
        std::error_code ec;
        fs::create_directories(dest.parent_path(), ec);
        if (ec) { m_error = "Não foi possível criar a pasta de \"" + entry.name + "\": " + ec.message(); discardStaged(); return false; }

        std::vector<unsigned char> bytes;
        std::string err;
        if ((m_fault && m_fault("stage", entry.name)) || !package.extract(entry, &bytes, &err)) {
            m_error = err.empty() ? "Falha simulada ao preparar \"" + entry.name + "\"." : err;
            discardStaged(); return false;
        }
        const fs::path temp = dest.string() + kNew;
        {
            std::ofstream out(temp, std::ios::binary | std::ios::trunc);
            if (out) out.write(reinterpret_cast<const char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
            out.flush();
            if (!out) {
                m_error = "Não foi possível gravar \"" + entry.name + "\" (disco cheio ou sem permissão).";
                out.close(); discardStaged(); return false;
            }
        }
        std::error_code sizeEc;
        if (fs::file_size(temp, sizeEc) != entry.size || sizeEc) {
            m_error = "Gravação incompleta de \"" + entry.name + "\"."; discardStaged(); return false;
        }
    }
    m_staged = true;
    if (m_log) m_log("Preparados " + std::to_string(m_journal.size()) + " ficheiros.");
    return true;
}

bool InstallTransaction::swap()
{
    if (!m_staged || m_swapped) { m_error = "Ordem de etapas inválida."; return false; }
    m_swapped = true;
    for (auto &item : m_journal) {
        const fs::path dest = pathOf(item.rel);
        const fs::path oldPath = dest.string() + kOld;
        const fs::path newPath = dest.string() + kNew;
        std::error_code ec;

        if (m_fault && m_fault("swap", item.rel)) { m_error = "Falha simulada ao instalar \"" + item.rel + "\"."; rollback(); return false; }

        item.hadOriginal = fs::exists(dest, ec) && !ec;
        if (item.hadOriginal) {
            fs::remove(oldPath, ec);                // resto de tentativa anterior
            ec.clear();
            fs::rename(dest, oldPath, ec);
            if (ec) { m_error = "Não foi possível pôr de lado \"" + item.rel + "\": " + ec.message(); rollback(); return false; }
        }
        fs::rename(newPath, dest, ec);
        if (ec) {
            m_error = "Não foi possível instalar \"" + item.rel + "\": " + ec.message();
            if (item.hadOriginal) { std::error_code undo; fs::rename(oldPath, dest, undo); }
            rollback(); return false;
        }
        item.swapped = true;
    }
    if (m_log) m_log("Ficheiros substituídos: " + std::to_string(m_journal.size()));
    return true;
}

bool InstallTransaction::verify(const ZipPackage &package)
{
    for (const auto &entry : package.files()) {
        std::error_code ec;
        const auto size = fs::file_size(pathOf(entry.name), ec);
        if (ec || size != entry.size || (m_fault && m_fault("verify", entry.name))) {
            m_error = "Verificação falhou para \"" + entry.name + "\".";
            return false;
        }
    }
    return true;
}

void InstallTransaction::commit()
{
    if (m_done) return;
    m_done = true;
    for (const auto &item : m_journal) {
        std::error_code ec;
        fs::remove(pathOf(item.rel).string() + kOld, ec);   // ficheiro em uso: fica para a próxima limpeza
    }
}

bool InstallTransaction::rollback()
{
    if (m_done) return false;
    m_done = true;
    bool allRestored = true;
    for (auto it = m_journal.rbegin(); it != m_journal.rend(); ++it) {
        const fs::path dest = pathOf(it->rel);
        const fs::path oldPath = dest.string() + kOld;
        std::error_code ec;
        fs::remove(dest.string() + kNew, ec);
        if (it->swapped) {
            ec.clear();
            fs::remove(dest, ec);
            if (ec) { allRestored = false; if (m_log) m_log("Rollback: não foi possível remover " + it->rel); }
        }
        if (it->hadOriginal) {
            ec.clear();
            if (fs::exists(oldPath, ec)) {
                fs::rename(oldPath, dest, ec);
                if (ec) { allRestored = false; if (m_log) m_log("Rollback: não foi possível repor " + it->rel + ": " + ec.message()); }
            }
        }
    }
    if (m_log) m_log(allRestored ? "Rollback concluído." : "Rollback incompleto.");
    return allRestored;
}

std::size_t InstallTransaction::cleanLeftovers(const fs::path &installDir, const LogFn &log)
{
    std::size_t removed = 0;
    std::error_code ec;
    for (fs::recursive_directory_iterator it(installDir, fs::directory_options::skip_permission_denied, ec), end;
         !ec && it != end; it.increment(ec)) {
        std::error_code e2;
        if (!it->is_regular_file(e2)) continue;
        const std::string name = it->path().filename().string();
        const auto ends = [&](const char *suffix) {
            const std::string s(suffix);
            return name.size() > s.size() && name.compare(name.size() - s.size(), s.size(), s) == 0;
        };
        if (ends(kOld) || ends(kNew)) {
            if (fs::remove(it->path(), e2)) { ++removed; if (log) log("Removido resto: " + name); }
        }
    }
    return removed;
}

} // namespace vytrix::update
