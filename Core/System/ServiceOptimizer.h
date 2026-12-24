#pragma once

#include <QFutureWatcher>
#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

class ServiceClient;
class SystemOperations;

// Windows Services: análise dinâmica da máquina real e as três ações principais
// (abrangente, conservador e reverter). Toda a decisão final é tomada, outra vez,
// no serviço privilegiado; a interface só mostra e pede.
class ServiceOptimizer final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool analyzing READ analyzing NOTIFY busyChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(bool analysisReady READ analysisReady NOTIFY analysisChanged)
    Q_PROPERTY(QVariantList entries READ entries NOTIFY analysisChanged)
    Q_PROPERTY(QVariantMap summary READ summary NOTIFY analysisChanged)
    Q_PROPERTY(QVariantList results READ results NOTIFY resultsChanged)
    Q_PROPERTY(QVariantMap resultSummary READ resultSummary NOTIFY resultsChanged)
    Q_PROPERTY(int progressDone READ progressDone NOTIFY progressChanged)
    Q_PROPERTY(int progressTotal READ progressTotal NOTIFY progressChanged)
    Q_PROPERTY(QString analysisError READ analysisError NOTIFY analysisChanged)
    Q_PROPERTY(bool canApply READ canApply NOTIFY busyChanged)

public:
    ServiceOptimizer(ServiceClient *client, SystemOperations *operations, QObject *parent = nullptr);

    bool analyzing() const { return m_analyzing; }
    bool busy() const { return m_analyzing || m_applying; }
    bool analysisReady() const { return m_ready; }
    QVariantList entries() const { return m_entries; }
    QVariantMap summary() const { return m_summary; }
    QVariantList results() const { return m_results; }
    QVariantMap resultSummary() const { return m_resultSummary; }
    int progressDone() const { return m_done; }
    int progressTotal() const { return m_total; }
    QString analysisError() const { return m_error; }
    bool canApply() const;

    Q_INVOKABLE void analyze();
    // mode: "comprehensive" | "conservative". Devolve o resumo ANTES de executar.
    Q_INVOKABLE QVariantMap preview(const QString &mode) const;
    Q_INVOKABLE void apply(const QString &mode);
    Q_INVOKABLE void revertAll();

signals:
    void busyChanged();
    void analysisChanged();
    void resultsChanged();
    void progressChanged();
    void operationFinished(bool success, const QString &title, const QString &message);

private:
    void finishAnalysis();
    void finishApply(const QVariantList &results, const QString &title, bool revert);
    void setBusy(bool analyzing, bool applying);

    ServiceClient *m_client = nullptr;
    SystemOperations *m_operations = nullptr;
    QFutureWatcher<QVariantMap> m_analysisWatcher;
    QFutureWatcher<QVariantList> m_applyWatcher;
    QVariantList m_entries;
    QVariantMap m_summary;
    QVariantList m_results;
    QVariantMap m_resultSummary;
    QString m_error;
    bool m_analyzing = false;
    bool m_applying = false;
    bool m_ready = false;
    bool m_revertRun = false;
    QString m_runTitle;
    int m_done = 0;
    int m_total = 0;
};
