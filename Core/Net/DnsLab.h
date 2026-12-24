#pragma once

#include <QFutureWatcher>
#include <QObject>
#include <QVariantList>
#include <QVariantMap>

#include <atomic>
#include <memory>

// Benchmark DNS multi-resolver (spec 01 §3.4). Consultas DNS reais por UDP/53 a cada resolver
// (nunca ICMP), com aquecimento, rondas com ordem rotativa, mediana, P95 e taxa de sucesso.
// Não altera o DNS do Windows. Aplicar/restaurar continua em NetworkManager (snapshot + rollback).
class DnsLab final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList providers READ providers CONSTANT)
    Q_PROPERTY(QString catalogVersion READ catalogVersion CONSTANT)
    Q_PROPERTY(QVariantList results READ results NOTIFY resultsChanged)
    Q_PROPERTY(QString bestProviderId READ bestProviderId NOTIFY resultsChanged)
    Q_PROPERTY(QString verdict READ verdict NOTIFY resultsChanged)
    Q_PROPERTY(QString measuredAt READ measuredAt NOTIFY resultsChanged)
    Q_PROPERTY(QString measuredVia READ measuredVia NOTIFY resultsChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(double progress READ progress NOTIFY busyChanged)
    Q_PROPERTY(QString status READ status NOTIFY busyChanged)

public:
    explicit DnsLab(QObject *parent = nullptr);
    ~DnsLab() override;

    QVariantList providers() const { return m_providers; }
    QString catalogVersion() const { return m_catalogVersion; }
    QVariantList results() const { return m_results; }
    QString bestProviderId() const { return m_best; }
    QString verdict() const { return m_verdict; }
    QString measuredAt() const { return m_measuredAt; }
    QString measuredVia() const { return m_measuredVia; }
    bool busy() const { return m_busy; }
    double progress() const { return m_progress; }
    QString status() const { return m_status; }

    // sourceIPv4: IP do adaptador escolhido (opcional). includeIPv6: mede também os resolvers IPv6.
    Q_INVOKABLE void run(const QString &sourceIPv4, bool includeIPv6);
    Q_INVOKABLE void cancel();

public slots:
    void reportProgress(double fraction, const QString &what);

signals:
    void resultsChanged();
    void busyChanged();
    void operationFinished(bool success, const QString &title, const QString &message);

private:
    QVariantList m_providers, m_results;
    QString m_catalogVersion, m_best, m_verdict, m_measuredAt, m_measuredVia, m_status;
    bool m_busy = false;
    double m_progress = 0;
    QFutureWatcher<QVariantMap> m_watcher;
    std::shared_ptr<std::atomic<bool>> m_cancel = std::make_shared<std::atomic<bool>>(false);
};
