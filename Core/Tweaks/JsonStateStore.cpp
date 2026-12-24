#include "JsonStateStore.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>

using namespace vx;

namespace {

constexpr int kMaxHistory = 500;

QString typeName(RegType t)
{
    switch (t) {
    case RegType::Dword: return QStringLiteral("dword");
    case RegType::Qword: return QStringLiteral("qword");
    case RegType::String: return QStringLiteral("sz");
    }
    return QStringLiteral("dword");
}

RegType typeFrom(const QString &s)
{
    if (s == QLatin1String("qword")) return RegType::Qword;
    if (s == QLatin1String("sz")) return RegType::String;
    return RegType::Dword;
}

QJsonObject valueToJson(const RegValue &v)
{
    QJsonObject o;
    o[QStringLiteral("type")] = typeName(v.type);
    o[QStringLiteral("number")] = QString::number(v.number);  // texto: sem perder bits dos QWORD
    o[QStringLiteral("text")] = QString::fromStdString(v.text);
    return o;
}

RegValue valueFromJson(const QJsonObject &o)
{
    RegValue v;
    v.type = typeFrom(o.value(QStringLiteral("type")).toString());
    v.number = o.value(QStringLiteral("number")).toString().toULongLong();
    v.text = o.value(QStringLiteral("text")).toString().toStdString();
    return v;
}

} // namespace

JsonStateStore::JsonStateStore(const QString &filePath)
    : m_path(filePath)
{
    load();
}

void JsonStateStore::load()
{
    QFile f(m_path);
    if (!f.open(QIODevice::ReadOnly)) return;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject()) return;
    m_snapshots = doc.object().value(QStringLiteral("snapshots")).toObject();
    m_history = doc.object().value(QStringLiteral("history")).toArray();
}

bool JsonStateStore::flush(std::string &err)
{
    QDir().mkpath(QFileInfo(m_path).absolutePath());
    QSaveFile f(m_path);
    if (!f.open(QIODevice::WriteOnly)) {
        err = f.errorString().toStdString();
        return false;
    }
    QJsonObject root;
    root[QStringLiteral("version")] = 1;
    root[QStringLiteral("snapshots")] = m_snapshots;
    root[QStringLiteral("history")] = m_history;
    f.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    if (!f.commit()) {
        err = f.errorString().toStdString();
        return false;
    }
    return true;
}

bool JsonStateStore::saveSnapshot(const Snapshot &s, std::string &err)
{
    QJsonArray entries;
    for (const auto &e : s.entries) {
        QJsonObject o;
        o[QStringLiteral("hive")] = e.key.hive == Hive::HKLM ? QStringLiteral("HKLM")
                                  : e.key.hive == Hive::NvDrs ? QStringLiteral("NVDRS") : QStringLiteral("HKCU");
        o[QStringLiteral("path")] = QString::fromStdString(e.key.path);
        o[QStringLiteral("name")] = QString::fromStdString(e.key.name);
        o[QStringLiteral("existed")] = e.existed;
        o[QStringLiteral("value")] = valueToJson(e.value);
        entries.append(o);
    }
    QJsonObject snap;
    snap[QStringLiteral("timestamp")] = QString::number(s.timestamp);
    snap[QStringLiteral("entries")] = entries;

    const QString id = QString::fromStdString(s.tweakId);
    const QJsonValue previous = m_snapshots.value(id);
    m_snapshots[id] = snap;
    if (!flush(err)) {
        // não ficou gravado em disco: não fingir que está guardado
        if (previous.isUndefined()) m_snapshots.remove(id); else m_snapshots[id] = previous;
        return false;
    }
    return true;
}

bool JsonStateStore::loadSnapshot(const std::string &tweakId, Snapshot &out)
{
    const QString id = QString::fromStdString(tweakId);
    if (!m_snapshots.contains(id)) return false;
    const QJsonObject snap = m_snapshots.value(id).toObject();
    out = Snapshot{};
    out.tweakId = tweakId;
    out.timestamp = snap.value(QStringLiteral("timestamp")).toString().toLongLong();
    const QJsonArray entries = snap.value(QStringLiteral("entries")).toArray();
    for (const QJsonValue &v : entries) {
        const QJsonObject o = v.toObject();
        SnapshotEntry e;
        const QString hive = o.value(QStringLiteral("hive")).toString();
        e.key.hive = hive == QLatin1String("HKLM") ? Hive::HKLM : hive == QLatin1String("NVDRS") ? Hive::NvDrs : Hive::HKCU;
        e.key.path = o.value(QStringLiteral("path")).toString().toStdString();
        e.key.name = o.value(QStringLiteral("name")).toString().toStdString();
        e.existed = o.value(QStringLiteral("existed")).toBool();
        e.value = valueFromJson(o.value(QStringLiteral("value")).toObject());
        out.entries.push_back(std::move(e));
    }
    return true;
}

bool JsonStateStore::eraseSnapshot(const std::string &tweakId, std::string &err)
{
    const QString id = QString::fromStdString(tweakId);
    if (!m_snapshots.contains(id)) return true;
    const QJsonValue previous = m_snapshots.value(id);
    m_snapshots.remove(id);
    if (!flush(err)) {
        m_snapshots[id] = previous;
        return false;
    }
    return true;
}

std::vector<std::string> JsonStateStore::snapshotIds()
{
    std::vector<std::string> ids;
    for (const QString &k : m_snapshots.keys())
        ids.push_back(k.toStdString());
    return ids;
}

void JsonStateStore::appendHistory(const HistoryEntry &h)
{
    QJsonObject o;
    o[QStringLiteral("ts")] = QString::number(h.timestamp);
    o[QStringLiteral("id")] = QString::fromStdString(h.tweakId);
    o[QStringLiteral("action")] = QString::fromStdString(h.action);
    o[QStringLiteral("ok")] = h.ok;
    o[QStringLiteral("detail")] = QString::fromStdString(h.detail);
    m_history.append(o);
    while (m_history.size() > kMaxHistory)
        m_history.removeAt(0);
    std::string ignored;
    flush(ignored);  // o histórico é informativo: se falhar, não bloqueia nada
}

std::vector<HistoryEntry> JsonStateStore::history(size_t limit)
{
    std::vector<HistoryEntry> out;
    for (int i = m_history.size() - 1; i >= 0 && out.size() < limit; --i) {
        const QJsonObject o = m_history.at(i).toObject();
        HistoryEntry h;
        h.timestamp = o.value(QStringLiteral("ts")).toString().toLongLong();
        h.tweakId = o.value(QStringLiteral("id")).toString().toStdString();
        h.action = o.value(QStringLiteral("action")).toString().toStdString();
        h.ok = o.value(QStringLiteral("ok")).toBool();
        h.detail = o.value(QStringLiteral("detail")).toString().toStdString();
        out.push_back(std::move(h));
    }
    return out;
}
