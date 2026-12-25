#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <QTimer>

#include "Service/ServiceProtocol.h"

class ServiceClient final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool connected READ connected NOTIFY statusChanged)
    Q_PROPERTY(bool installed READ installed NOTIFY statusChanged)
    Q_PROPERTY(bool installAvailable READ installAvailable NOTIFY statusChanged)
    Q_PROPERTY(bool running READ running NOTIFY statusChanged)
    Q_PROPERTY(int failedBoots READ failedBoots NOTIFY statusChanged)
    Q_PROPERTY(int snapshotCount READ snapshotCount NOTIFY statusChanged)
    Q_PROPERTY(int changedServiceCount READ changedServiceCount NOTIFY statusChanged)
    Q_PROPERTY(bool recoveryPending READ recoveryPending NOTIFY statusChanged)
    Q_PROPERTY(bool expertRestorePointReady READ expertRestorePointReady NOTIFY statusChanged)
    Q_PROPERTY(quint32 gamePerfSnapshotMask READ gamePerfSnapshotMask NOTIFY statusChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusChanged)

public:
    explicit ServiceClient(QObject *parent = nullptr);

    bool connected() const { return m_connected; }
    bool installed() const { return m_installed; }
    bool installAvailable() const { return m_installAvailable; }
    bool running() const { return m_running; }
    int failedBoots() const { return m_failedBoots; }
    int snapshotCount() const { return m_snapshotCount; }
    int changedServiceCount() const { return m_changedServices; }
    bool recoveryPending() const { return m_recoveryPending; }
    bool expertRestorePointReady() const { return m_expertRestorePointReady; }
    quint32 gamePerfSnapshotMask() const { return static_cast<quint32>(m_gamePerfSnapshotMask); }
    QString statusText() const { return m_statusText; }

    // Windows Services dinâmicos. O nome é revalidado no serviço privilegiado.
    // Resultado: ok, skipped, stoppedNow, message, win32Error.
    QVariantMap disableService(const QString &serviceName, bool comprehensive);
    QVariantMap restoreServiceByName(const QString &serviceName);
    // Só serviços do ledger. Resultado: ok, restored, failed, skipped, message.
    QVariantMap restoreAllServices();
    // Nomes dos serviços alterados (leitura do ledger privilegiado).
    QStringList changedServiceNames();
    bool setTaskEnabled(const QString &taskId, bool enabled, QString *error = nullptr);
    bool restoreTask(const QString &taskId, QString *error = nullptr);
    bool restoreAll(QString *error = nullptr);
    bool restoreGamePerfPriority(const QString &executable, QString *error = nullptr);

    Q_INVOKABLE bool gamePerfSnapshotAvailable(const QString &executable) const;
    Q_INVOKABLE void refresh();
    Q_INVOKABLE bool installService();
    Q_INVOKABLE bool uninstallService();
    Q_INVOKABLE bool createRestorePoint();
    Q_INVOKABLE void markBootHealthy();

signals:
    void statusChanged();
    void operationFinished(bool success, const QString &title, const QString &message);

private:
    bool send(vytrix::service::Action action, std::uint32_t resourceId,
              std::uint32_t value, vytrix::service::Response *response,
              QString *error = nullptr, const QString &serviceName = QString()) const;
    bool launchInstaller(const wchar_t *argument, const QString &title);
    static bool taskIdForName(const QString &name, std::uint32_t &id);
    void updateStatusText();

    QTimer m_refreshTimer;
    bool m_connected = false;
    bool m_installed = false;
    bool m_installAvailable = false;
    bool m_running = false;
    int m_failedBoots = 0;
    int m_snapshotCount = 0;
    int m_changedServices = 0;
    bool m_recoveryPending = false;
    bool m_expertRestorePointReady = false;
    std::uint32_t m_gamePerfSnapshotMask = 0;
    QString m_statusText = QStringLiteral("Serviço VYTRIX não instalado.");
};
