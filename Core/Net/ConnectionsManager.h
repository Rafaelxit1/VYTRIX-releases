#pragma once

#include <QFutureWatcher>
#include <QObject>
#include <QProcess>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

#include <atomic>
#include <memory>

class NetworkManager;

// Connections / Route Optimizer Lite (spec 01 §5): perfis de jogos/aplicações, análise da rota local,
// probes controlados e comparação conservadora de interfaces. Predominantemente só de leitura:
// NÃO altera rotas nem interfaces; Multipath não existe sem relays remotos.
class ConnectionsManager final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList profiles READ profiles NOTIFY profilesChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(double progress READ progress NOTIFY busyChanged)
    Q_PROPERTY(QString status READ status NOTIFY busyChanged)
    Q_PROPERTY(QVariantMap analysis READ analysis NOTIFY analysisChanged)
    Q_PROPERTY(bool traceRunning READ traceRunning NOTIFY traceChanged)
    Q_PROPERTY(QString traceKind READ traceKind NOTIFY traceChanged)
    Q_PROPERTY(QString traceOutput READ traceOutput NOTIFY traceChanged)

public:
    explicit ConnectionsManager(NetworkManager *network, const QString &dataDir, QObject *parent = nullptr);
    ~ConnectionsManager() override;

    QVariantList profiles() const { return m_profiles; }
    bool busy() const { return m_busy; }
    double progress() const { return m_progress; }
    QString status() const { return m_status; }
    QVariantMap analysis() const { return m_analysis; }
    bool traceRunning() const { return m_trace && m_trace->state() != QProcess::NotRunning; }
    QString traceKind() const { return m_traceKind; }
    QString traceOutput() const { return m_traceOutput; }

    // Abre o seletor de ficheiros do Windows; devolve o .exe escolhido ("" se cancelado).
    Q_INVOKABLE QString pickExecutable();
    Q_INVOKABLE QString addProfile(const QString &name, const QString &exePath, const QString &group, const QString &targets);
    Q_INVOKABLE bool updateProfile(const QString &id, const QString &name, const QString &group, const QString &targets);
    Q_INVOKABLE bool removeProfile(const QString &id);

    Q_INVOKABLE void analyze(const QString &target);
    Q_INVOKABLE void cancel();
    // kind: "tracert" | "pathping". O destino tem de ser o IP resolvido pela última análise.
    Q_INVOKABLE void runTrace(const QString &kind, const QString &ip);
    Q_INVOKABLE QString exportAnalysis(bool hideSensitive);

public slots:
    void reportProgress(double fraction, const QString &what) { m_progress = fraction; m_status = what; emit busyChanged(); }

signals:
    void profilesChanged();
    void busyChanged();
    void analysisChanged();
    void traceChanged();
    void operationFinished(bool success, const QString &title, const QString &message);

private:
    bool loadProfiles();
    bool saveProfiles();
    void setBusy(bool b, const QString &status = {});

    NetworkManager *m_network;
    QString m_dataDir;
    QVariantList m_profiles;
    bool m_busy = false;
    double m_progress = 0;
    QString m_status;
    QVariantMap m_analysis;
    QFutureWatcher<QVariantMap> m_watcher;
    std::shared_ptr<std::atomic<bool>> m_cancel = std::make_shared<std::atomic<bool>>(false);
    QProcess *m_trace = nullptr;
    QTimer m_traceTimeout;
    QString m_traceKind, m_traceOutput;
};
