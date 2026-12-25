#pragma once

#include <QObject>
#include <QJsonArray>
#include <QJsonObject>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <QString>
#include <QStringList>
#include <QVector>

class SystemOperations;

class GameAgentManager final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList games READ games NOTIFY stateChanged)
    Q_PROPERTY(QVariantList runningGames READ runningGames NOTIFY stateChanged)
    Q_PROPERTY(int runningCount READ runningCount NOTIFY stateChanged)
    Q_PROPERTY(bool autoApply READ autoApply NOTIFY stateChanged)
    Q_PROPERTY(bool useGamePowerPlan READ useGamePowerPlan NOTIFY stateChanged)
    Q_PROPERTY(bool stateReady READ stateReady CONSTANT)
    Q_PROPERTY(QString stateError READ stateError CONSTANT)
    Q_PROPERTY(QString status READ status NOTIFY stateChanged)
    Q_PROPERTY(QString gpuPreferenceInfo READ gpuPreferenceInfo CONSTANT)

public:
    explicit GameAgentManager(const QString &stateFile, SystemOperations *systemOperations,
                              QObject *parent = nullptr);
    ~GameAgentManager() override;

    QVariantList games() const;
    QVariantList runningGames() const;
    int runningCount() const;
    bool autoApply() const { return m_autoApply; }
    bool useGamePowerPlan() const { return m_useGamePowerPlan; }
    bool stateReady() const { return m_stateReady; }
    QString stateError() const { return m_stateError; }
    QString status() const { return m_status; }
    QString gpuPreferenceInfo() const;

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void rescanLibrary();
    Q_INVOKABLE bool addGameFromDialog();
    Q_INVOKABLE bool removeGame(const QString &gameId);
    Q_INVOKABLE bool launchGame(const QString &gameId);
    Q_INVOKABLE bool setGamePriority(const QString &gameId, const QString &priority);
    Q_INVOKABLE bool setGameGpuPreference(const QString &gameId, bool enabled);
    Q_INVOKABLE void setAutoApply(bool enabled);
    Q_INVOKABLE void setUseGamePowerPlan(bool enabled);
    bool restoreAllManagedChanges(QString *error = nullptr);

signals:
    void stateChanged();
    void operationFinished(bool success, const QString &title, const QString &message);

private:
    struct ProcessInfo {
        QString gameId;
        QString gameName;
        QString imageName;
        QString imagePath;
        quint32 processId = 0;
        quint64 creationTime = 0;
        quint32 priorityClass = 0;
        bool priorityApplied = false;
        QString note;
    };

    struct ActiveSession {
        QString gameId;
        QString imagePath;
        quint32 processId = 0;
        quint64 creationTime = 0;
        quint32 originalPriority = 0;
    };

    bool loadState();
    bool saveState(QString *error = nullptr) const;
    bool validateState(const QJsonObject &root, QString *error) const;
    int customGameIndex(const QString &gameId) const;
    QVariantMap gameMap(const QString &gameId, const QString &name, const QString &imageName,
                        const QString &imagePath, bool builtin, const ProcessInfo *process) const;
    QVector<ProcessInfo> enumerateRunningGames() const;
    void reconcileSessions(const QVector<ProcessInfo> &processes);
    bool applyRuntimePriority(const ProcessInfo &process);
    bool restoreRuntimePriority(const ActiveSession &session) const;
    void restoreAllRuntimePriorities();
    void managePowerPlan(int activeGames);
    void setStatus(const QString &status);
    void finish(bool success, const QString &title, const QString &message);
    QString priorityForGame(const QString &gameId) const;
    QString normalizedPath(const QString &path) const;
    bool writeGpuPreference(QJsonObject &game, bool enabled, QString *error);
    bool restoreGpuPreference(QJsonObject &game, QString *error);
    bool saveAndNotify(const QString &title, const QString &message);
    void removeStaleSessions(const QVector<ProcessInfo> &processes);
    void scanInstalledLibraries();
    QVariantMap discoveredGameMap(const QVariantMap &game, const ProcessInfo *process) const;
    const ProcessInfo *runningProcessFor(const QString &gameId) const;
    bool gameIsListed(const QString &gameId) const;
    void hideLauncherWindows() const;

    QString m_stateFile;
    QVariantList m_discoveredGames;
    qint64 m_lastLibraryScanMs = 0;
    QString m_steamRoot;
    QString m_steamExe;
    QString m_epicLauncher;
    QString m_riotClient;
    QJsonArray m_customGames;
    QJsonObject m_gameProfiles;
    QVector<ProcessInfo> m_runningProcesses;
    QVector<ActiveSession> m_activeSessions;
    QTimer m_pollTimer;
    SystemOperations *m_systemOperations = nullptr;
    bool m_stateReady = true;
    bool m_autoApply = false;
    bool m_useGamePowerPlan = false;
    bool m_ownedPowerPlan = false;
    QString m_stateError;
    QString m_status = QStringLiteral("À procura de jogos conhecidos e adicionados manualmente.");
};
