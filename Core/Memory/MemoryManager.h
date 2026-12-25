#pragma once

#include <QFutureWatcher>
#include <QObject>
#include <QSettings>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

// RAM: mede memória e processos reais. Fecha aplicações só por pedido confirmado (WM_CLOSE).
// A limpeza apara working sets de processos de utilizador elegíveis; nunca termina processos.
class MemoryManager final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool supported READ supported CONSTANT)
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(bool hasData READ hasData NOTIFY changed)
    Q_PROPERTY(double totalGb READ totalGb NOTIFY changed)
    Q_PROPERTY(double availGb READ availGb NOTIFY changed)
    Q_PROPERTY(double usedGb READ usedGb NOTIFY changed)
    Q_PROPERTY(double usedPct READ usedPct NOTIFY changed)
    Q_PROPERTY(double commitUsedGb READ commitUsedGb NOTIFY changed)
    Q_PROPERTY(double commitLimitGb READ commitLimitGb NOTIFY changed)
    Q_PROPERTY(double commitPct READ commitPct NOTIFY changed)
    Q_PROPERTY(int pressureLevel READ pressureLevel NOTIFY changed)
    Q_PROPERTY(QString pressureText READ pressureText NOTIFY changed)
    Q_PROPERTY(QString updatedAt READ updatedAt NOTIFY changed)
    Q_PROPERTY(QString lastAction READ lastAction NOTIFY lastActionChanged)
    Q_PROPERTY(QVariantList processes READ processes NOTIFY changed)
    Q_PROPERTY(QVariantList history READ history NOTIFY changed)
    Q_PROPERTY(QString lastCleanedAt READ lastCleanedAt NOTIFY cleanChanged)
    Q_PROPERTY(QString lastCleanedLabel READ lastCleanedLabel NOTIFY cleanChanged)
    Q_PROPERTY(double lastFreedMb READ lastFreedMb NOTIFY cleanChanged)
    Q_PROPERTY(QString lastFreedText READ lastFreedText NOTIFY cleanChanged)
    Q_PROPERTY(bool autoCleanEnabled READ autoCleanEnabled WRITE setAutoCleanEnabled NOTIFY routineChanged)
    Q_PROPERTY(QString autoCleanTrigger READ autoCleanTrigger WRITE setAutoCleanTrigger NOTIFY routineChanged)
    Q_PROPERTY(int autoCleanIntervalMinutes READ autoCleanIntervalMinutes WRITE setAutoCleanIntervalMinutes NOTIFY routineChanged)
    Q_PROPERTY(QStringList exclusions READ exclusions NOTIFY exclusionsChanged)
    Q_PROPERTY(bool isAdmin READ isAdmin CONSTANT)

public:
    explicit MemoryManager(QObject *parent = nullptr);
    ~MemoryManager() override;

    bool supported() const;
    bool active() const { return m_active; }
    void setActive(bool on);
    bool busy() const { return m_busy; }
    bool hasData() const { return m_hasData; }
    double totalGb() const { return m_total; }
    double availGb() const { return m_avail; }
    double usedGb() const { return m_total - m_avail; }
    double usedPct() const { return m_total > 0 ? 100.0 * (m_total - m_avail) / m_total : 0.0; }
    double commitUsedGb() const { return m_commitUsed; }
    double commitLimitGb() const { return m_commitLimit; }
    double commitPct() const { return m_commitLimit > 0 ? 100.0 * m_commitUsed / m_commitLimit : 0.0; }
    int pressureLevel() const { return m_pressureLevel; }
    QString pressureText() const { return m_pressureText; }
    QString updatedAt() const { return m_updatedAt; }
    QString lastAction() const { return m_lastAction; }
    QVariantList processes() const { return m_processes; }
    QVariantList history() const { return m_history; }
    QString lastCleanedAt() const { return m_lastCleanedAt; }
    QString lastCleanedLabel() const;
    double lastFreedMb() const { return m_lastFreedMb; }
    QString lastFreedText() const;
    bool autoCleanEnabled() const { return m_autoCleanEnabled; }
    void setAutoCleanEnabled(bool on);
    QString autoCleanTrigger() const { return m_autoCleanTrigger; }
    void setAutoCleanTrigger(const QString &trigger);
    int autoCleanIntervalMinutes() const { return m_autoCleanIntervalMinutes; }
    void setAutoCleanIntervalMinutes(int minutes);
    QStringList exclusions() const { return m_exclusions; }
    bool isAdmin() const;

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void closeGroup(const QString &groupId);
    Q_INVOKABLE void cleanOwnTemp();
    // Apara working sets de processos de utilizador elegíveis. Nunca fecha nem termina aplicações.
    Q_INVOKABLE void cleanRam();
    Q_INVOKABLE bool addExclusion(const QString &value);
    Q_INVOKABLE bool removeExclusion(const QString &value);
    void notifyGamesRunning(int count);

signals:
    void activeChanged();
    void busyChanged();
    void changed();
    void lastActionChanged();
    void cleanChanged();
    void routineChanged();
    void exclusionsChanged();
    void operationFinished(bool success, const QString &title, const QString &message);

private:
    void setBusy(bool b);
    void setLastAction(const QString &s);
    void loadSettings();
    void saveSettings() const;
    void maybeAutoClean();
    void applyCleanResult(const QVariantMap &result);

    bool m_active = false, m_busy = false, m_hasData = false;
    double m_total = 0, m_avail = 0, m_commitUsed = 0, m_commitLimit = 0;
    int m_pressureLevel = 0;
    QString m_pressureText, m_updatedAt, m_lastAction;
    QVariantList m_processes, m_history;
    QString m_lastCleanedAt;
    double m_lastFreedMb = 0;
    bool m_autoCleanEnabled = false;
    QString m_autoCleanTrigger = QStringLiteral("threshold");
    int m_autoCleanIntervalMinutes = 60;
    QStringList m_exclusions;
    int m_runningGames = 0;
    qint64 m_lastCleanMs = 0;
    QTimer m_timer;
    QTimer m_routineTimer;
    QFutureWatcher<QVariantMap> m_scanWatcher;
    QFutureWatcher<QVariantMap> m_closeWatcher;
    QFutureWatcher<QVariantMap> m_cleanWatcher;
    QSettings m_store;
};
