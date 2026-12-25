#pragma once

#include <QObject>
#include <QString>

class SystemCleanerManager;
class StartupManager;
class NetworkManager;
class SystemOperations;
class TweakModel;
class GameAgentManager;

class MaintenanceManager final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(bool restoring READ restoring NOTIFY restoringChanged)

public:
    MaintenanceManager(NetworkManager *network, SystemOperations *system,
                       TweakModel *tweaks, GameAgentManager *gameAgent,
                       StartupManager *startup, QObject *parent = nullptr);

    QString status() const { return m_status; }
    bool restoring() const { return m_restoring; }

    bool restoreAllForUninstall(QString *error = nullptr);
    Q_INVOKABLE bool prepareAndLaunchUninstaller();

signals:
    void statusChanged();
    void restoringChanged();
    void operationFinished(bool success, const QString &title, const QString &message);

private:
    void setStatus(const QString &status);
    NetworkManager *m_network = nullptr;
    SystemOperations *m_system = nullptr;
    TweakModel *m_tweaks = nullptr;
    GameAgentManager *m_gameAgent = nullptr;
    StartupManager *m_startup = nullptr;
    QString m_status = QStringLiteral("Preparado para manutenção.");
    bool m_restoring = false;
};
