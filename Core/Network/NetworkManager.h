#pragma once

#include <QObject>
#include <QFutureWatcher>
#include <QJsonObject>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <QString>
#include <QStringList>

class NetworkManager final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList adapters READ adapters NOTIFY adaptersChanged)
    Q_PROPERTY(QVariantList pingHistory READ pingHistory NOTIFY monitorChanged)
    Q_PROPERTY(QVariantList tcpSettings READ tcpSettings NOTIFY tcpSettingsChanged)
    Q_PROPERTY(QVariantMap dnsBenchmark READ dnsBenchmark NOTIFY dnsBenchmarkChanged)
    Q_PROPERTY(QString monitorTarget READ monitorTarget NOTIFY monitorChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString stateError READ stateError CONSTANT)
    Q_PROPERTY(bool isAdmin READ isAdmin CONSTANT)
    Q_PROPERTY(bool stateReady READ stateReady CONSTANT)
    Q_PROPERTY(bool monitoring READ monitoring NOTIFY monitorChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(double pingAverage READ pingAverage NOTIFY monitorChanged)
    Q_PROPERTY(double pingJitter READ pingJitter NOTIFY monitorChanged)
    Q_PROPERTY(double packetLoss READ packetLoss NOTIFY monitorChanged)
    Q_PROPERTY(bool gameTrafficPriority READ gameTrafficPriority NOTIFY gameTrafficChanged)
    Q_PROPERTY(QString gameTrafficStatus READ gameTrafficStatus NOTIFY gameTrafficChanged)
    Q_PROPERTY(QStringList gameTrafficTargets READ gameTrafficTargets NOTIFY gameTrafficChanged)

public:
    explicit NetworkManager(const QString &stateFile, QObject *parent = nullptr);

    QVariantList adapters() const { return m_adapters; }
    QVariantList pingHistory() const { return m_pingHistory; }
    QVariantList tcpSettings() const { return m_tcpSettings; }
    QVariantMap dnsBenchmark() const { return m_dnsBenchmark; }
    QString monitorTarget() const { return m_monitorTarget; }
    QString status() const { return m_status; }
    QString stateError() const { return m_stateError; }
    bool isAdmin() const;
    bool stateReady() const { return m_stateReady; }
    bool monitoring() const { return m_monitoring; }
    bool busy() const { return m_busy; }
    double pingAverage() const { return m_pingAverage; }
    double pingJitter() const { return m_pingJitter; }
    double packetLoss() const { return m_packetLoss; }
    bool gameTrafficPriority() const { return m_gameTrafficPriority; }
    QString gameTrafficStatus() const { return m_gameTrafficStatus; }
    QStringList gameTrafficTargets() const { return m_gameTrafficTargets; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE bool applyDnsPreset(const QString &adapterId, const QString &presetId, bool enableDoh);
    Q_INVOKABLE bool restoreDns(const QString &adapterId);
    Q_INVOKABLE bool hasDnsSnapshot(const QString &adapterId) const;
    Q_INVOKABLE void benchmarkDns(const QString &resolverAddress, const QString &adapterId);
    Q_INVOKABLE void startMonitor(const QString &target);
    Q_INVOKABLE void stopMonitor();
    Q_INVOKABLE bool setNagleOptimization(const QString &adapterId, bool enabled);
    Q_INVOKABLE bool restoreAdapterSettings(const QString &adapterId);
    Q_INVOKABLE bool hasAdapterSnapshot(const QString &adapterId) const;
    Q_INVOKABLE bool setTcpAutotuningNormal(const QString &settingName);
    Q_INVOKABLE bool restoreTcpSettings(const QString &settingName);
    bool restoreAllManagedChanges(QString *error = nullptr);
    Q_INVOKABLE bool setGameTrafficPriority(bool enabled);
    Q_INVOKABLE bool restoreGameTrafficPriority();
    void syncGameTrafficTargets(const QStringList &imageNames);

signals:
    void adaptersChanged();
    void monitorChanged();
    void tcpSettingsChanged();
    void dnsBenchmarkChanged();
    void statusChanged();
    void busyChanged();
    void operationFinished(bool success, const QString &title, const QString &message);
    void gameTrafficChanged();

private:
    bool loadState();
    bool saveState(QString *error = nullptr) const;
    bool ensureStateReady(const QString &title);
    void setStatus(const QString &status);
    void refreshAdapters();
    void refreshTcpSettings();
    void queuePingSample();
    void appendPingSample(const QVariantMap &sample);
    void updateMonitorMetrics();
    void setBusy(bool busy);
    bool applyGameTrafficPolicies(QString *error);
    bool removeGameTrafficPolicies(QString *error);
    QStringList desiredGameExecutables() const;

    bool m_gameTrafficPriority = false;
    QString m_gameTrafficStatus = QStringLiteral("Prioridade de jogo desligada");
    QStringList m_gameTrafficTargets;

    QString m_stateFile;
    QJsonObject m_state;
    QVariantList m_adapters;
    QVariantList m_pingHistory;
    QVariantList m_tcpSettings;
    QVariantMap m_dnsBenchmark;
    QString m_monitorTarget;
    QString m_status = QStringLiteral("Pronto");
    QString m_stateError;
    bool m_stateReady = true;
    bool m_monitoring = false;
    bool m_busy = false;
    double m_pingAverage = 0.0;
    double m_pingJitter = 0.0;
    double m_packetLoss = 0.0;
    QTimer m_monitorTimer;
    QFutureWatcher<QVariantMap> m_pingWatcher;
    QFutureWatcher<QVariantMap> m_dnsWatcher;
};
