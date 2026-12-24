#pragma once

#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

#include "RegistryTypes.h"
#include "StateStore.h"
#include "Tweak.h"

namespace vx {

enum class TweakState {
    Inactive,  // sem snapshot: o VYTRIX não mexeu nisto
    Active,    // snapshot existe e o registo tem os valores do tweak
    Drifted    // snapshot existe mas algo (Windows, driver, outro programa) mudou os valores
};

struct Result {
    bool ok = true;
    std::string error;
    bool needsReboot = false;
};

struct RevertAllResult {
    int restored = 0;
    int failed = 0;
    std::vector<std::string> errors;
};

// Regras (iguais para todos os tweaks):
//  1. apply: lê os valores originais -> guarda snapshot -> escreve -> LÊ DE VOLTA e verifica.
//     Se algo falhar, desfaz o que já escreveu e apaga o snapshot (nada fica a meio).
//  2. revert: repõe exatamente o que estava (ou apaga o valor se não existia), verifica,
//     e só então apaga o snapshot. Se falhar, o snapshot fica para tentar outra vez.
//  3. O estado "Active" nunca é adivinhado: compara-se o registo real com o tweak.
class TweakEngine {
public:
    using Clock = std::function<int64_t()>;

    TweakEngine(IRegistry &reg, IStateStore &store, Clock clock = {});

    void setCatalog(std::vector<TweakDef> defs);
    const std::vector<TweakDef> &catalog() const { return m_defs; }
    const TweakDef *find(const std::string &id) const;

    Result apply(const std::string &id);
    Result revert(const std::string &id);
    TweakState state(const std::string &id);
    RevertAllResult revertAll();

private:
    bool restoreEntry(const SnapshotEntry &e, std::string &err);
    bool matchesTarget(const TweakDef &def, std::string &err);
    void log(const std::string &id, const char *action, bool ok, const std::string &detail);
    int64_t now() const;

    IRegistry &m_reg;
    IStateStore &m_store;
    Clock m_clock;
    std::vector<TweakDef> m_defs;
    std::unordered_map<std::string, size_t> m_index;
};

} // namespace vx
