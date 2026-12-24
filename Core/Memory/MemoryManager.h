#pragma once

#include <QFutureWatcher>
#include <QObject>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

// RAM Cleaner (spec 01 §4): mede memória e processos reais e fecha aplicações SÓ por pedido
// confirmado (WM_CLOSE). Nunca usa EmptyWorkingSet em massa nem TerminateProcess.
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

    // Atualiza as medições (assíncrono).
    Q_INVOKABLE void refresh();
    // Pede o encerramento normal (WM_CLOSE) às instâncias do grupo (nome + caminho completo) que
    // o utilizador viu, depois de revalidar PID, hora de criação e caminho. Nunca força o fecho.
    Q_INVOKABLE void closeGroup(const QString &groupId);
    // Apaga só a cache/ficheiros temporários do próprio VYTRIX.
    Q_INVOKABLE void cleanOwnTemp();

signals:
    void activeChanged();
    void busyChanged();
    void changed();
    void lastActionChanged();
    void operationFinished(bool success, const QString &title, const QString &message);

private:
    void setBusy(bool b);
    void setLastAction(const QString &s);

    bool m_active = false, m_busy = false, m_hasData = false;
    double m_total = 0, m_avail = 0, m_commitUsed = 0, m_commitLimit = 0;
    int m_pressureLevel = 0;
    QString m_pressureText, m_updatedAt, m_lastAction;
    QVariantList m_processes, m_history;
    QTimer m_timer;
    QFutureWatcher<QVariantMap> m_scanWatcher;
    QFutureWatcher<QVariantMap> m_closeWatcher;
};
