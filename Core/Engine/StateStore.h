#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "RegistryTypes.h"

namespace vx {

// Valor original de uma chave ANTES de o VYTRIX lhe mexer.
struct SnapshotEntry {
    RegKey key;
    bool existed = false;
    RegValue value;  // só vale se existed == true
};

struct Snapshot {
    std::string tweakId;
    int64_t timestamp = 0;
    std::vector<SnapshotEntry> entries;
};

struct HistoryEntry {
    int64_t timestamp = 0;
    std::string tweakId;
    std::string action;  // "apply" | "revert" | "drift-fix"
    bool ok = true;
    std::string detail;
};

// Onde ficam os snapshots (no Windows: ficheiro JSON em %LOCALAPPDATA%).
class IStateStore {
public:
    virtual ~IStateStore() = default;
    virtual bool saveSnapshot(const Snapshot &s, std::string &err) = 0;
    virtual bool loadSnapshot(const std::string &tweakId, Snapshot &out) = 0;  // false se não existir
    virtual bool eraseSnapshot(const std::string &tweakId, std::string &err) = 0;
    virtual std::vector<std::string> snapshotIds() = 0;
    virtual void appendHistory(const HistoryEntry &h) = 0;
    virtual std::vector<HistoryEntry> history(size_t limit) = 0;  // mais recentes primeiro
};

} // namespace vx
