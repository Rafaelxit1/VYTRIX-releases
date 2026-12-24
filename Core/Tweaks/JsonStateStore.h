#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QString>

#include "StateStore.h"

// Guarda os snapshots (valores originais) e o histórico num ficheiro JSON.
// Gravação atómica (QSaveFile): um corte de energia nunca deixa o ficheiro a meio.
class JsonStateStore : public vx::IStateStore
{
public:
    explicit JsonStateStore(const QString &filePath);

    bool saveSnapshot(const vx::Snapshot &s, std::string &err) override;
    bool loadSnapshot(const std::string &tweakId, vx::Snapshot &out) override;
    bool eraseSnapshot(const std::string &tweakId, std::string &err) override;
    std::vector<std::string> snapshotIds() override;
    void appendHistory(const vx::HistoryEntry &h) override;
    std::vector<vx::HistoryEntry> history(size_t limit) override;

    QString filePath() const { return m_path; }

private:
    void load();
    bool flush(std::string &err);

    QString m_path;
    QJsonObject m_snapshots;
    QJsonArray m_history;
};
