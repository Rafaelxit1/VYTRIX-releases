#pragma once

#include <QFutureWatcher>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

#include <atomic>
#include <deque>
#include <vector>

#include "GameCatalog.h"
#include "NetStats.h"
#include "RouteOwnership.h"
#include "RouteScoring.h"
#include "RouteSettings.h"
#include "RouteSwitch.h"
#include "RouteSystem.h"
#include "SessionState.h"

// Smart Gaming Routing — Etapas 1 e 2 (rotas diretas e interfaces locais). Sem relays, sem driver por aplicação.
// Só afirma o que mediu/verificou. Toda a rede corre em workers; a UI nunca bloqueia.
class RouteEngine final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantMap settings READ settings NOTIFY settingsChanged)
    Q_PROPERTY(QVariantMap controlStatus READ controlStatus NOTIFY settingsChanged)
    Q_PROPERTY(QString sessionState READ sessionState NOTIFY changed)
    Q_PROPERTY(QString sessionText READ sessionText NOTIFY changed)
    Q_PROPERTY(QString routeMode READ routeMode NOTIFY changed)         // Direct | Local Interface | Relay
    Q_PROPERTY(QString routeHealth READ routeHealth NOTIFY changed)     // Idle|Stable|Degraded|Switching|Restoring|Unavailable
    Q_PROPERTY(QString modeText READ modeText NOTIFY changed)
    Q_PROPERTY(QVariantMap game READ game NOTIFY changed)
    Q_PROPERTY(QVariantMap target READ target NOTIFY changed)
    Q_PROPERTY(QVariantMap currentStats READ currentStats NOTIFY changed)
    Q_PROPERTY(QVariantList series READ series NOTIFY changed)
    Q_PROPERTY(QVariantList candidates READ candidates NOTIFY changed)
    Q_PROPERTY(QVariantList hops READ hops NOTIFY changed)
    Q_PROPERTY(QVariantMap traceInfo READ traceInfo NOTIFY changed)
    Q_PROPERTY(QVariantList history READ history NOTIFY changed)
    Q_PROPERTY(QVariantList sessionLog READ sessionLog NOTIFY changed)
    Q_PROPERTY(QVariantMap recommendation READ recommendation NOTIFY changed)
    Q_PROPERTY(QVariantList managedRoutes READ managedRoutes NOTIFY changed)
    Q_PROPERTY(QVariantList observedEndpoints READ observedEndpoints NOTIFY changed)
    Q_PROPERTY(QVariantMap relay READ relay CONSTANT)
    Q_PROPERTY(QString perAppText READ perAppText CONSTANT)
    Q_PROPERTY(QString statusLine READ statusLine NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(bool isAdmin READ isAdmin CONSTANT)
    Q_PROPERTY(bool available READ available CONSTANT)

public:
    explicit RouteEngine(const QString &dataDir, QObject *parent = nullptr);
    ~RouteEngine() override;

    QVariantMap settings() const;
    QVariantMap controlStatus() const;
    QString sessionState() const { return QString::fromLatin1(vx::route::sessionStateName(m_machine.state())); }
    QString sessionText() const;
    QString routeMode() const;
    QString routeHealth() const;
    QString modeText() const;
    QVariantMap game() const;
    QVariantMap target() const { return m_targetInfo; }
    QVariantMap currentStats() const { return m_currentStats; }
    QVariantList series() const { return m_series; }
    QVariantList candidates() const { return m_candidates; }
    QVariantList hops() const { return m_hops; }
    QVariantMap traceInfo() const { return m_traceInfo; }
    QVariantList history() const { return m_history; }
    QVariantList sessionLog() const;
    QVariantMap recommendation() const { return m_recommendation; }
    QVariantList managedRoutes() const;
    QVariantList observedEndpoints() const { return m_observed; }
    QVariantMap relay() const;
    QString perAppText() const;
    QString statusLine() const { return m_statusLine; }
    bool busy() const;
    bool isAdmin() const { return m_admin; }
    bool available() const { return vx::route::systemAvailable(); }

    // Definições (persistem em QSettings; o estado EFETIVO vem de controlStatus).
    Q_INVOKABLE bool setSetting(const QString &key, const QVariant &value);

    // Jogo
    Q_INVOKABLE void play(const QString &gameId);
    Q_INVOKABLE void pickGameExecutable(const QString &gameId);
    Q_INVOKABLE void stopSession();

    // Rotas
    Q_INVOKABLE void testRoute();                                // uma ronda de medição + traceroute, sem alterar nada
    Q_INVOKABLE void traceNow();
    Q_INVOKABLE QVariantMap previewRoute(const QString &candidateId, const QString &destinationIp) const;
    Q_INVOKABLE void useRoute(const QString &candidateId, const QString &destinationIp); // aplica (já confirmado na UI)
    Q_INVOKABLE void restorePreviousRoute();
    Q_INVOKABLE void stopAllRouting();
    Q_INVOKABLE void clearHistory();

signals:
    void changed();
    void settingsChanged();
    void operationFinished(bool success, const QString &title, const QString &message);

private:
    struct Path {
        QString id;
        QString label;
        vx::route::PathMode mode = vx::route::PathMode::Direct;
        vx::route::IfaceInfo iface;
        bool isDirectDefault = false;
        std::deque<vx::net::Sample> window;
        std::deque<bool> roundBad;
        bool evidence = false;
        QString evidenceText;
        qint64 updatedMs = 0;
    };

    static constexpr int kWindow = 40;
    static constexpr int kSeries = 120;

    void tick();
    bool gameDetectionActive() const;
    bool measuringWanted() const;
    bool inSession() const;
    void startScan();
    void onScanFinished();
    void startTargetSelection();
    void onTargetSelected();
    void startRound();
    void onRoundFinished();
    void startApply(const QString &candidateId, const QString &destinationIp, bool automatic, const QString &reason);
    void onApplyFinished();
    void startRestore(const QString &reason, bool endSession);
    void finishRestore(const QVariantMap &result);
    void endSession(const QString &reason);
    void evaluate(qint64 nowMs);
    void rebuildPaths();
    void rebuildCandidates();
    void recomputeCurrent();
    void go(vx::route::SessionState to, const QString &reason, const QString &result = QStringLiteral("ok"));
    void addEvent(const QString &kind, const QString &title, const QString &detail,
                  const QString &before = QString(), const QString &after = QString());
    void notify(bool success, const QString &title, const QString &message);
    void saveSettings();
    void loadSettings();
    void saveLedger();
    void loadLedger();
    void saveHistory();
    void reconcileOnStart();
    Path *pathById(const QString &id);
    const Path *pathById(const QString &id) const;
    vx::route::PathMetrics metricsFor(const Path &p) const;
    vx::route::Limits limits() const;
    QString gameExePath(const QString &gameId) const;
    void markChanged();

    QString m_dir;
    vx::route::RouteSettings m_set;
    vx::route::SessionMachine m_machine;
    vx::route::SwitchController m_switch;
    vx::route::RouteLedger m_ledger;
    bool m_admin = false;

    QTimer m_timer;
    QTimer m_saveTimer;
    bool m_historyDirty = false;
    int m_secs = 0;
    int m_secsSinceRound = 1000;
    int m_launchWaitSecs = 0;

    // sessão
    QString m_gameId;
    quint32 m_pid = 0;
    quint64 m_ctime = 0;
    QString m_exePath;
    bool m_ambient = false;       // monitorização sem jogo (Live Route Monitoring)
    bool m_testOnly = false;      // "Test Route" manual
    QString m_targetHost, m_targetIp;
    QVariantMap m_targetInfo;
    QVariantList m_observed;
    quint64 m_directLuid = 0;
    QString m_currentId = QStringLiteral("direct");
    QString m_currentModeText;
    std::vector<Path> m_paths;
    int m_roundCount = 0;
    double m_bestMedianSeen = -1;
    qint64 m_lastDecisionKey = 0;
    QString m_lastDecisionText;
    qint64 m_sessionStartMs = 0;

    // resultados para a UI
    QVariantMap m_currentStats;
    QVariantList m_series;
    QVariantList m_candidates;
    QVariantList m_hops;
    QVariantMap m_traceInfo;
    QVariantList m_history;
    QVariantMap m_recommendation;
    QString m_statusLine;

    // workers
    QFutureWatcher<QVariantMap> m_scanWatch;
    QFutureWatcher<QVariantMap> m_targetWatch;
    QFutureWatcher<QVariantMap> m_roundWatch;
    QFutureWatcher<QVariantMap> m_traceWatch;
    QFutureWatcher<QVariantMap> m_applyWatch;
    QFutureWatcher<QVariantMap> m_restoreWatch;
    std::atomic<bool> m_cancelTrace{false};
    vx::route::ManagedRoute m_pendingRoute;
    bool m_pendingAutomatic = false;
    double m_pendingBaselineP95 = -1;
    QString m_pendingCandidateId;
    bool m_endAfterRestore = false;
    QString m_restoreReason;
    int m_failedRounds = 0;
};
