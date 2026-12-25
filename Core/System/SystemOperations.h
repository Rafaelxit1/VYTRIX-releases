#pragma once

#include <QObject>
#include <QJsonObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

class ServiceClient;

class SystemOperations final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList scheduledTasks READ scheduledTasks NOTIFY scheduledTasksChanged)
    Q_PROPERTY(QString activePowerPlan READ activePowerPlan NOTIFY powerChanged)
    Q_PROPERTY(bool gamePlanActive READ gamePlanActive NOTIFY powerChanged)
    Q_PROPERTY(bool powerRestoreAvailable READ powerRestoreAvailable NOTIFY powerChanged)
    Q_PROPERTY(bool isAdmin READ isAdmin CONSTANT)
    Q_PROPERTY(bool privilegedOperationsAvailable READ privilegedOperationsAvailable NOTIFY privilegeAvailabilityChanged)
    Q_PROPERTY(bool stateReady READ stateReady CONSTANT)
    Q_PROPERTY(QString stateError READ stateError CONSTANT)

public:
    explicit SystemOperations(const QString &stateFile, ServiceClient *serviceClient = nullptr, QObject *parent = nullptr);

    QVariantList scheduledTasks() const { return m_tasks; }
    QString activePowerPlan() const { return m_activePowerPlan; }
    bool gamePlanActive() const { return m_gamePlanActive; }
    bool powerRestoreAvailable() const { return m_powerRestoreAvailable; }
    bool isAdmin() const;
    bool privilegedOperationsAvailable() const;
    bool stateReady() const { return m_stateReady; }
    QString stateError() const { return m_stateError; }

    Q_INVOKABLE void refresh();
    // Snapshots locais de versões anteriores (ids fixos antigos). Só serviços.
    Q_INVOKABLE bool restoreService(const QString &serviceId);
    QVariantMap restoreLegacyServiceSnapshots();
    Q_INVOKABLE bool disableScheduledTask(const QString &taskId);
    Q_INVOKABLE bool restoreScheduledTask(const QString &taskId);
    Q_INVOKABLE bool activateGamePlan();
    Q_INVOKABLE bool restorePowerPlan();
    Q_INVOKABLE bool restoreAllManagedChanges();
    bool restoreAllManagedChanges(QString *error);

signals:
    void scheduledTasksChanged();
    void powerChanged();
    void privilegeAvailabilityChanged();
    void operationFinished(bool success, const QString &title, const QString &message);

private:
    bool loadState();
    bool saveState(QString *error = nullptr) const;
    void finish(bool success, const QString &title, const QString &message);
    bool ensureStateReady(const QString &title);

    QString m_stateFile;
    bool m_quiet = false;
    QString m_lastMessage;
    ServiceClient *m_serviceClient = nullptr;
    QJsonObject m_state;
    QVariantList m_tasks;
    QString m_activePowerPlan;
    QString m_activePowerGuid;
    bool m_gamePlanActive = false;
    bool m_powerRestoreAvailable = false;
    bool m_stateReady = true;
    QString m_stateError;
};
