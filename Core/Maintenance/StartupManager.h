#pragma once

#include <QObject>
#include <QHash>
#include <QJsonObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

class StartupManager final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList entries READ entries NOTIFY entriesChanged)
    Q_PROPERTY(bool stateReady READ stateReady CONSTANT)
    Q_PROPERTY(QString stateError READ stateError CONSTANT)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(int editableCount READ editableCount NOTIFY entriesChanged)

public:
    explicit StartupManager(const QString &stateFile, QObject *parent = nullptr);

    QVariantList entries() const { return m_entries; }
    bool stateReady() const { return m_stateReady; }
    QString stateError() const { return m_stateError; }
    QString status() const { return m_status; }
    int editableCount() const { return m_editableCount; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE bool setEntryEnabled(const QString &entryId, bool enabled);
    bool restoreAllManagedChanges(QString *error = nullptr);

signals:
    void entriesChanged();
    void statusChanged();
    void operationFinished(bool success, const QString &title, const QString &message);

private:
    bool loadState();
    bool saveState(QString *error = nullptr) const;
    bool validateState(const QJsonObject &state, QString *error) const;
    bool disableRegistryEntry(const QVariantMap &entry, QString *error);
    bool restoreRegistryEntry(const QString &entryId, QString *error);
    bool disableStartupFile(const QVariantMap &entry, QString *error);
    bool restoreStartupFile(const QString &entryId, QString *error);
    void setStatus(const QString &status);
    void finish(bool success, const QString &title, const QString &message);

    QString m_stateFile;
    QJsonObject m_state;
    QHash<QString, QVariantMap> m_records;
    QVariantList m_entries;
    QString m_stateError;
    QString m_status = QStringLiteral("Pronto para analisar o arranque do Windows.");
    int m_editableCount = 0;
    bool m_stateReady = true;
};
