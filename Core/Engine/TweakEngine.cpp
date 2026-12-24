#include "TweakEngine.h"

#include <ctime>

namespace vx {

namespace {
std::string describe(const RegKey &k)
{
    const char *root = k.hive == Hive::HKCU ? "HKCU" : k.hive == Hive::HKLM ? "HKLM" : "NVIDIA";
    return std::string(root) + "\\" + k.path + "\\" + k.name;
}
} // namespace

TweakEngine::TweakEngine(IRegistry &reg, IStateStore &store, Clock clock)
    : m_reg(reg), m_store(store), m_clock(std::move(clock))
{
}

int64_t TweakEngine::now() const
{
    return m_clock ? m_clock() : static_cast<int64_t>(std::time(nullptr));
}

void TweakEngine::setCatalog(std::vector<TweakDef> defs)
{
    m_defs = std::move(defs);
    m_index.clear();
    for (size_t i = 0; i < m_defs.size(); ++i)
        m_index[m_defs[i].id] = i;
}

const TweakDef *TweakEngine::find(const std::string &id) const
{
    auto it = m_index.find(id);
    return it == m_index.end() ? nullptr : &m_defs[it->second];
}

void TweakEngine::log(const std::string &id, const char *action, bool ok, const std::string &detail)
{
    HistoryEntry h;
    h.timestamp = now();
    h.tweakId = id;
    h.action = action;
    h.ok = ok;
    h.detail = detail;
    m_store.appendHistory(h);
}

bool TweakEngine::restoreEntry(const SnapshotEntry &e, std::string &err)
{
    if (e.existed) {
        if (!m_reg.write(e.key, e.value, err)) return false;
    } else {
        if (!m_reg.remove(e.key, err)) return false;
    }
    // verificação
    std::optional<RegValue> cur;
    if (!m_reg.read(e.key, cur, err)) return false;
    const bool ok = e.existed ? (cur && *cur == e.value) : !cur.has_value();
    if (!ok) {
        err = "o Windows não aceitou repor " + describe(e.key);
        return false;
    }
    return true;
}

bool TweakEngine::matchesTarget(const TweakDef &def, std::string &err)
{
    for (const auto &op : def.ops) {
        std::optional<RegValue> cur;
        if (!m_reg.read(op.key, cur, err)) return false;
        if (!cur || *cur != op.target) {
            err.clear();
            return false;
        }
    }
    return true;
}

TweakState TweakEngine::state(const std::string &id)
{
    Snapshot snap;
    if (!m_store.loadSnapshot(id, snap)) return TweakState::Inactive;
    const TweakDef *def = find(id);
    if (!def) return TweakState::Active;  // snapshot órfão (catálogo mudou): continua a poder ser revertido
    std::string err;
    return matchesTarget(*def, err) ? TweakState::Active : TweakState::Drifted;
}

Result TweakEngine::apply(const std::string &id)
{
    const TweakDef *def = find(id);
    if (!def) return {false, "tweak desconhecido: " + id, false};
    if (def->ops.empty()) return {false, "tweak sem operações: " + id, false};

    std::string err;
    Snapshot existing;
    const bool hasSnapshot = m_store.loadSnapshot(id, existing);

    Snapshot snap;
    if (hasSnapshot) {
        // Já foi aplicado antes (ex.: Drifted): mantém o original e só repõe os valores do tweak.
        snap = existing;
    } else {
        snap.tweakId = id;
        snap.timestamp = now();
        for (const auto &op : def->ops) {
            SnapshotEntry e;
            e.key = op.key;
            std::optional<RegValue> cur;
            if (!m_reg.read(op.key, cur, err)) {
                std::string msg = "não foi possível ler " + describe(op.key) + ": " + err;
                log(id, "apply", false, msg);
                return {false, msg, false};
            }
            e.existed = cur.has_value();
            if (cur) e.value = *cur;
            snap.entries.push_back(std::move(e));
        }
        // O snapshot é gravado ANTES de escrever: se o programa morrer a meio, o original está seguro.
        if (!m_store.saveSnapshot(snap, err)) {
            std::string msg = "não foi possível guardar o estado original: " + err;
            log(id, "apply", false, msg);
            return {false, msg, false};
        }
    }

    auto rollback = [&](size_t upto) {
        if (hasSnapshot) return;  // original já era anterior a esta tentativa; mantém-se o snapshot
        for (size_t i = 0; i < upto && i < snap.entries.size(); ++i) {
            std::string ignored;
            restoreEntry(snap.entries[i], ignored);
        }
        std::string ignored;
        m_store.eraseSnapshot(id, ignored);
    };

    for (size_t i = 0; i < def->ops.size(); ++i) {
        const auto &op = def->ops[i];
        if (!m_reg.write(op.key, op.target, err)) {
            rollback(i + 1);
            std::string msg = "falhou ao escrever " + describe(op.key) + ": " + err;
            log(id, "apply", false, msg);
            return {false, msg, false};
        }
    }
    for (size_t i = 0; i < def->ops.size(); ++i) {
        const auto &op = def->ops[i];
        std::optional<RegValue> cur;
        if (!m_reg.read(op.key, cur, err) || !cur || *cur != op.target) {
            rollback(def->ops.size());
            std::string msg = "verificação falhou em " + describe(op.key) +
                              " (o Windows não manteve o valor)";
            log(id, "apply", false, msg);
            return {false, msg, false};
        }
    }

    log(id, hasSnapshot ? "drift-fix" : "apply", true, {});
    return {true, {}, def->reboot};
}

Result TweakEngine::revert(const std::string &id)
{
    Snapshot snap;
    if (!m_store.loadSnapshot(id, snap))
        return {true, {}, false};  // nada para reverter

    std::string firstError;
    for (auto it = snap.entries.rbegin(); it != snap.entries.rend(); ++it) {
        std::string err;
        if (!restoreEntry(*it, err) && firstError.empty())
            firstError = err;
    }
    if (!firstError.empty()) {
        log(id, "revert", false, firstError);
        return {false, firstError, false};  // snapshot fica: pode tentar de novo
    }

    std::string err;
    if (!m_store.eraseSnapshot(id, err)) {
        log(id, "revert", false, err);
        return {false, "valores repostos, mas não foi possível limpar o estado: " + err, false};
    }
    const TweakDef *def = find(id);
    log(id, "revert", true, {});
    return {true, {}, def ? def->reboot : false};
}

RevertAllResult TweakEngine::revertAll()
{
    RevertAllResult out;
    for (const auto &id : m_store.snapshotIds()) {
        Result r = revert(id);
        if (r.ok) {
            ++out.restored;
        } else {
            ++out.failed;
            out.errors.push_back(id + ": " + r.error);
        }
    }
    return out;
}

} // namespace vx
