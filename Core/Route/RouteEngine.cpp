#include "RouteEngine.h"

#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSaveFile>
#include <QSettings>
#include <QThread>
#include <QUrl>
#include <QtConcurrent>

#include <algorithm>
#include <cmath>
#include <map>
#include <optional>

#include "NetBridge.h"
#include "NetProbe.h"

using namespace vx::route;

namespace {

qint64 nowMs() { return QDateTime::currentMSecsSinceEpoch(); }
QString clockText(qint64 ms) { return QDateTime::fromMSecsSinceEpoch(ms).toString(QStringLiteral("HH:mm:ss")); }

QVariantMap routeToMap(const ManagedRoute &r)
{
    QVariantMap m;
    m.insert(QStringLiteral("destination"), QString::fromStdString(r.destination));
    m.insert(QStringLiteral("prefixLen"), r.prefixLen);
    m.insert(QStringLiteral("ifLuid"), QVariant::fromValue<qulonglong>(r.ifLuid));
    m.insert(QStringLiteral("ifIndex"), static_cast<uint>(r.ifIndex));
    m.insert(QStringLiteral("nextHop"), QString::fromStdString(r.nextHop));
    m.insert(QStringLiteral("metric"), static_cast<uint>(r.metric));
    m.insert(QStringLiteral("createdAtMs"), QVariant::fromValue<qlonglong>(r.createdAtMs));
    m.insert(QStringLiteral("reason"), QString::fromStdString(r.reason));
    return m;
}

ManagedRoute routeFromMap(const QVariantMap &m)
{
    ManagedRoute r;
    r.destination = m.value(QStringLiteral("destination")).toString().toStdString();
    r.prefixLen = m.value(QStringLiteral("prefixLen")).toInt();
    r.ifLuid = m.value(QStringLiteral("ifLuid")).toULongLong();
    r.ifIndex = m.value(QStringLiteral("ifIndex")).toUInt();
    r.nextHop = m.value(QStringLiteral("nextHop")).toString().toStdString();
    r.metric = m.value(QStringLiteral("metric")).toUInt();
    r.createdAtMs = m.value(QStringLiteral("createdAtMs")).toLongLong();
    r.reason = m.value(QStringLiteral("reason")).toString().toStdString();
    return r;
}

// ---------------------------------------------------------------- workers (nunca na thread da UI)

QVariantMap scanWorker(const QString &gameId)
{
    QVariantMap out;
    out.insert(QStringLiteral("found"), false);
    const GameProfile *g = findGame(gameId.toStdString());
    if (!g) return out;
    int unreadable = 0;
    for (const auto &p : findProcesses(g->processNames)) {
        if (p.path.empty() || p.creationTime == 0) { ++unreadable; continue; }   // sem caminho não se assume que é o jogo
        if (!pathMatchesGame(*g, p.path)) continue;
        out.insert(QStringLiteral("found"), true);
        out.insert(QStringLiteral("pid"), static_cast<uint>(p.pid));
        out.insert(QStringLiteral("ctime"), QVariant::fromValue<qulonglong>(p.creationTime));
        out.insert(QStringLiteral("path"), QString::fromStdString(p.path));
        QVariantList eps;
        for (const auto &e : tcpEndpointsForPid(p.pid)) {
            QVariantMap m;
            m.insert(QStringLiteral("ip"), QString::fromStdString(e.remoteIp));
            m.insert(QStringLiteral("port"), static_cast<int>(e.remotePort));
            m.insert(QStringLiteral("category"), QStringLiteral("observado (TCP)"));
            eps.push_back(m);
        }
        out.insert(QStringLiteral("endpoints"), eps);
        break;
    }
    out.insert(QStringLiteral("unreadable"), unreadable);
    return out;
}

QVariantMap targetWorker(const QString &gameId, const QString &region)
{
    QVariantMap out;
    out.insert(QStringLiteral("ok"), false);
    const GameProfile *g = findGame(gameId.toStdString());
    if (!g) { out.insert(QStringLiteral("error"), QStringLiteral("Perfil de jogo desconhecido.")); return out; }
    double bestMedian = -1;
    QVariantList tested;
    for (const auto &e : g->endpoints) {
        if (region != QLatin1String("auto") && QString::fromStdString(e.region) != region) continue;
        std::vector<std::string> ips;
        std::string err;
        QVariantMap row;
        row.insert(QStringLiteral("host"), QString::fromStdString(e.host));
        row.insert(QStringLiteral("label"), QString::fromStdString(e.label));
        row.insert(QStringLiteral("region"), QString::fromStdString(e.region));
        if (!vx::net::resolveHost(e.host, ips, err) || ips.empty()) {
            row.insert(QStringLiteral("state"), QStringLiteral("Não resolvido"));
            tested.push_back(row);
            continue;
        }
        const std::string ip = ips.front();
        if (!isPublicIPv4(ip)) {   // só IPv4 público (as rotas geridas são host IPv4)
            row.insert(QStringLiteral("state"), QStringLiteral("Sem IPv4 público"));
            tested.push_back(row);
            continue;
        }
        std::vector<double> rtts;
        for (int i = 0; i < 3; ++i) {
            const auto r = vx::net::icmpPing(ip, 1200);
            if (r.replied) rtts.push_back(r.rttMs);
            QThread::msleep(80);
        }
        row.insert(QStringLiteral("ip"), QString::fromStdString(ip));
        if (rtts.empty()) {
            row.insert(QStringLiteral("state"), QStringLiteral("Sem resposta ICMP"));
        } else {
            const double med = vx::net::median(rtts);
            row.insert(QStringLiteral("medianMs"), med);
            row.insert(QStringLiteral("state"), QStringLiteral("OK"));
            if (bestMedian < 0 || med < bestMedian) {
                bestMedian = med;
                out.insert(QStringLiteral("ok"), true);
                out.insert(QStringLiteral("host"), QString::fromStdString(e.host));
                out.insert(QStringLiteral("ip"), QString::fromStdString(ip));
                out.insert(QStringLiteral("label"), QString::fromStdString(e.label));
                out.insert(QStringLiteral("region"), QString::fromStdString(e.region));
            }
        }
        tested.push_back(row);
    }
    out.insert(QStringLiteral("tested"), tested);
    if (!out.value(QStringLiteral("ok")).toBool())
        out.insert(QStringLiteral("error"), QStringLiteral("Nenhum destino de diagnóstico respondeu a ICMP (pode estar limitado). Sem destino não há medição."));
    return out;
}

QVariantMap roundWorker(const QString &targetIp, const QVariantList &paths, int probes, int timeoutMs)
{
    QVariantMap out;
    const std::string ip = targetIp.toStdString();
    QVariantList results;
    for (const QVariant &pv : paths) {
        const QVariantMap p = pv.toMap();
        const std::string src = p.value(QStringLiteral("unbound")).toBool() ? std::string() : p.value(QStringLiteral("sourceIp")).toString().toStdString();
        const quint64 luid = p.value(QStringLiteral("luid")).toULongLong();
        uint64_t in0 = 0, out0 = 0, in1 = 0, out1 = 0;
        const bool c0 = luid != 0 && interfaceOctets(luid, in0, out0);
        QVariantList samples;
        int received = 0;
        for (int i = 0; i < probes; ++i) {
            const auto r = vx::net::icmpPing(ip, timeoutMs, src);
            if (r.replied) { samples.push_back(r.rttMs); ++received; }
            else samples.push_back(-1.0);
            QThread::msleep(60);
        }
        const bool c1 = luid != 0 && interfaceOctets(luid, in1, out1);
        QVariantMap row;
        row.insert(QStringLiteral("id"), p.value(QStringLiteral("id")));
        row.insert(QStringLiteral("samples"), samples);
        row.insert(QStringLiteral("sent"), probes);
        row.insert(QStringLiteral("received"), received);
        row.insert(QStringLiteral("haveCounters"), c0 && c1);
        row.insert(QStringLiteral("outDelta"), QVariant::fromValue<qulonglong>((c0 && c1 && out1 >= out0) ? out1 - out0 : 0));
        results.push_back(row);
    }
    out.insert(QStringLiteral("results"), results);
    const auto br = vx::net::bestRoute(ip);
    out.insert(QStringLiteral("routeOk"), br.ok);
    out.insert(QStringLiteral("routeLuid"), QVariant::fromValue<qulonglong>(br.ok ? luidFromIndex(br.ifIndex) : 0));
    out.insert(QStringLiteral("routeNextHop"), QString::fromStdString(br.nextHop));
    out.insert(QStringLiteral("routeSource"), QString::fromStdString(br.sourceAddress));
    return out;
}

QVariantMap traceWorker(const QString &ip, std::atomic<bool> *cancel)
{
    QVariantMap out;
    const TraceResult t = traceRoute(ip.toStdString(), 20, 2, 1000, std::string(), cancel);
    out.insert(QStringLiteral("ok"), t.ok);
    out.insert(QStringLiteral("error"), QString::fromStdString(t.error));
    out.insert(QStringLiteral("method"), QString::fromStdString(t.method));
    out.insert(QStringLiteral("reached"), t.destinationReached);
    QVariantList hops;
    for (const auto &h : t.hops) {
        QVariantMap m;
        m.insert(QStringLiteral("ttl"), h.ttl);
        m.insert(QStringLiteral("address"), QString::fromStdString(h.address));
        m.insert(QStringLiteral("tries"), h.tries);
        m.insert(QStringLiteral("replies"), h.replies);
        m.insert(QStringLiteral("minMs"), h.minMs);
        m.insert(QStringLiteral("medianMs"), h.medianMs);
        m.insert(QStringLiteral("destination"), h.reachedDestination);
        // Um salto mudo NÃO é perda de pacotes: muitos routers limitam respostas ICMP/TTL expirado.
        m.insert(QStringLiteral("state"), h.reachedDestination ? QStringLiteral("Destino")
                                          : (h.replies > 0 ? QStringLiteral("Respondeu") : QStringLiteral("Sem resposta ICMP")));
        hops.push_back(m);
    }
    out.insert(QStringLiteral("hops"), hops);
    return out;
}

// Cria a rota, relê a tabela, mede pelo caminho aplicado e reverte se não se confirmar.
QVariantMap applyWorker(const QVariantMap &job)
{
    QVariantMap out;
    const ManagedRoute r = routeFromMap(job.value(QStringLiteral("route")).toMap());
    const QString ip = QString::fromStdString(r.destination);
    out.insert(QStringLiteral("created"), false);
    out.insert(QStringLiteral("verified"), false);
    out.insert(QStringLiteral("rolledBack"), false);
    out.insert(QStringLiteral("rollbackOk"), true);
    std::string err;
    if (!createHostRoute(r, err)) { out.insert(QStringLiteral("error"), QString::fromStdString(err)); return out; }
    out.insert(QStringLiteral("created"), true);

    // 1) a tabela de rotas do Windows tem de escolher a interface/next-hop pretendidos
    const auto br = vx::net::bestRoute(r.destination);
    const bool routeOk = br.ok && luidFromIndex(br.ifIndex) == r.ifLuid && br.nextHop == r.nextHop;
    out.insert(QStringLiteral("bestRouteOk"), routeOk);

    // 2) sondas pelo caminho aplicado (sem origem forçada) + contadores da interface
    uint64_t in0 = 0, out0 = 0, in1 = 0, out1 = 0;
    const bool c0 = interfaceOctets(r.ifLuid, in0, out0);
    std::vector<vx::net::Sample> samples;
    int received = 0;
    const int probes = 8;
    for (int i = 0; i < probes; ++i) {
        const auto p = vx::net::icmpPing(r.destination, 1200);
        if (p.replied) { samples.push_back(p.rttMs); ++received; } else samples.push_back(std::nullopt);
        QThread::msleep(80);
    }
    const bool c1 = interfaceOctets(r.ifLuid, in1, out1);
    const quint64 delta = (c0 && c1 && out1 >= out0) ? out1 - out0 : 0;
    const auto s = vx::net::summarize(samples);
    out.insert(QStringLiteral("outDelta"), QVariant::fromValue<qulonglong>(delta));
    out.insert(QStringLiteral("received"), received);
    out.insert(QStringLiteral("sent"), probes);
    out.insert(QStringLiteral("p95Ms"), s.hasRtt ? s.p95Ms : -1.0);
    out.insert(QStringLiteral("lossPct"), s.lossPct);
    const bool counters = c0 && c1 && delta >= static_cast<quint64>(received) * 50;
    out.insert(QStringLiteral("countersOk"), counters);
    const double baseline = job.value(QStringLiteral("baselineP95")).toDouble();
    const double minGain = job.value(QStringLiteral("minGainMs")).toDouble();
    const double maxLoss = job.value(QStringLiteral("maxLossPct")).toDouble();
    const bool improved = s.hasRtt && baseline > 0 && s.p95Ms <= baseline - minGain && s.lossPct <= maxLoss;
    out.insert(QStringLiteral("improved"), improved);
    const bool verified = routeOk && counters && received >= probes / 2 && hostRouteExists(r);
    out.insert(QStringLiteral("verified"), verified);

    if (!(verified && improved)) {
        std::string derr;
        const bool gone = deleteHostRoute(r, derr);
        out.insert(QStringLiteral("rolledBack"), true);
        out.insert(QStringLiteral("rollbackOk"), gone && !hostRouteExists(r));
        if (!gone) out.insert(QStringLiteral("rollbackError"), QString::fromStdString(derr));
        QString why;
        if (!routeOk) why = QStringLiteral("o Windows não escolheu a interface/next-hop pretendidos");
        else if (!counters) why = QStringLiteral("o tráfego de teste não foi confirmado nos contadores da interface");
        else if (received < probes / 2) why = QStringLiteral("o destino não respondeu pelo novo caminho");
        else why = QStringLiteral("a medição pelo novo caminho não foi melhor (p95 %1 ms → %2 ms)")
                       .arg(baseline, 0, 'f', 0).arg(s.hasRtt ? s.p95Ms : -1.0, 0, 'f', 0);
        out.insert(QStringLiteral("error"), why);
    }
    return out;
}

QVariantMap restoreWorker(const QVariantList &routes)
{
    QVariantMap out;
    QVariantList removed;
    QStringList errors;
    for (const QVariant &v : routes) {
        const ManagedRoute r = routeFromMap(v.toMap());
        std::string err;
        if (deleteHostRoute(r, err)) removed.push_back(v.toMap());
        else errors << QString::fromStdString(r.destination) + QStringLiteral(": ") + QString::fromStdString(err);
    }
    out.insert(QStringLiteral("removed"), removed);
    out.insert(QStringLiteral("errors"), errors);
    return out;
}

} // namespace

// ============================================================================ RouteEngine

RouteEngine::RouteEngine(const QString &dataDir, QObject *parent)
    : QObject(parent), m_dir(dataDir)
{
    QDir().mkpath(m_dir);
    m_admin = isElevated();
    loadSettings();
    m_switch.setConfig(toSwitchConfig(m_set));
    loadLedger();

    // histórico persistido
    {
        QFile f(m_dir + QStringLiteral("/route-history.json"));
        if (f.open(QIODevice::ReadOnly)) {
            const QJsonDocument d = QJsonDocument::fromJson(f.readAll());
            if (d.isArray())
                for (const QJsonValue &v : d.array()) m_history.push_back(v.toObject().toVariantMap());
        }
        while (m_history.size() > 300) m_history.removeFirst();
    }

    connect(&m_timer, &QTimer::timeout, this, &RouteEngine::tick);
    m_timer.setInterval(1000);
    m_timer.start();
    m_saveTimer.setInterval(5000);
    connect(&m_saveTimer, &QTimer::timeout, this, [this] { if (m_historyDirty) saveHistory(); });
    m_saveTimer.start();

    connect(&m_scanWatch, &QFutureWatcher<QVariantMap>::finished, this, &RouteEngine::onScanFinished);
    connect(&m_targetWatch, &QFutureWatcher<QVariantMap>::finished, this, &RouteEngine::onTargetSelected);
    connect(&m_roundWatch, &QFutureWatcher<QVariantMap>::finished, this, &RouteEngine::onRoundFinished);
    connect(&m_applyWatch, &QFutureWatcher<QVariantMap>::finished, this, &RouteEngine::onApplyFinished);
    connect(&m_restoreWatch, &QFutureWatcher<QVariantMap>::finished, this, [this] { finishRestore(m_restoreWatch.result()); });
    connect(&m_traceWatch, &QFutureWatcher<QVariantMap>::finished, this, [this] {
        const QVariantMap r = m_traceWatch.result();
        if (r.value(QStringLiteral("ok")).toBool()) {
            m_hops = r.value(QStringLiteral("hops")).toList();
            QVariantMap info;
            info.insert(QStringLiteral("method"), r.value(QStringLiteral("method")));
            info.insert(QStringLiteral("destinationReached"), r.value(QStringLiteral("reached")));
            info.insert(QStringLiteral("measuredAt"), clockText(nowMs()));
            info.insert(QStringLiteral("target"), m_targetIp);
            info.insert(QStringLiteral("note"), QStringLiteral("Um salto sem resposta ICMP não é perda real: muitos routers limitam estas respostas. A perda até ao destino mede-se à parte."));
            m_traceInfo = info;
        } else if (r.value(QStringLiteral("error")).toString() != QLatin1String("Cancelado.")) {
            notify(false, tr("Route Explorer"), r.value(QStringLiteral("error")).toString());
        }
        markChanged();
    });

    QTimer::singleShot(0, this, [this] { reconcileOnStart(); });
}

RouteEngine::~RouteEngine()
{
    m_cancelTrace = true;
    m_timer.stop();
    for (QFutureWatcher<QVariantMap> *w : {&m_scanWatch, &m_targetWatch, &m_roundWatch, &m_traceWatch, &m_applyWatch, &m_restoreWatch})
        if (w->isRunning()) w->waitForFinished();
    if (m_historyDirty) saveHistory();
    // As rotas geridas ficam no ledger; no próximo arranque são reconciliadas/restauradas.
}

// ---------------------------------------------------------------------------------------- estado/propriedades

QString RouteEngine::sessionText() const
{
    const SessionState s = m_machine.state();
    if (s == SessionState::Idle && m_ambient) return tr("Monitorização contínua (sem jogo)");
    if (s == SessionState::Monitoring && m_currentId != QLatin1String("direct")) return tr("Rota seleccionada e verificada");
    return QString::fromUtf8(sessionStateText(s));
}

QString RouteEngine::routeMode() const
{
    return m_currentId == QLatin1String("direct") ? QStringLiteral("Direct") : QStringLiteral("Local Interface");
}

QString RouteEngine::routeHealth() const
{
    switch (m_machine.state()) {
    case SessionState::Idle: return m_ambient ? QStringLiteral("Stable") : QStringLiteral("Idle");
    case SessionState::RouteDegraded: return QStringLiteral("Degraded");
    case SessionState::ApplyingRoute:
    case SessionState::VerifyingRoute:
    case SessionState::SwitchingRoute: return QStringLiteral("Switching");
    case SessionState::RestoringRoute: return QStringLiteral("Restoring");
    case SessionState::Unavailable:
    case SessionState::Error: return QStringLiteral("Unavailable");
    case SessionState::Monitoring:
    case SessionState::DirectOnly: return QStringLiteral("Stable");
    default: return QStringLiteral("Idle");
    }
}

QString RouteEngine::modeText() const
{
    if (!m_set.autoOptimize) return tr("Optimização automática desligada — só medições manuais.");
    QString t = tr("Optimização automática: limitada — só rotas diretas/interfaces locais.");
    t += QStringLiteral(" ") + tr("Relay Network não configurada.");
    return t;
}

bool RouteEngine::busy() const
{
    return m_applyWatch.isRunning() || m_restoreWatch.isRunning();
}

QVariantMap RouteEngine::settings() const
{
    QVariantMap m;
    for (const auto &kv : settingsToMap(m_set)) m.insert(QString::fromStdString(kv.first), QString::fromStdString(kv.second));
    // booleanos como bool verdadeiros para o QML
    RouteSettings copy = m_set;
    for (const char *k : kBoolKeys) m.insert(QString::fromLatin1(k), *boolField(copy, k));
    m.insert(QStringLiteral("intervalSec"), m_set.intervalSec);
    m.insert(QStringLiteral("minSamples"), m_set.minSamples);
    m.insert(QStringLiteral("maxLossPct"), m_set.maxLossPct);
    m.insert(QStringLiteral("maxJitterMs"), m_set.maxJitterMs);
    m.insert(QStringLiteral("minImprovePct"), m_set.minImprovePct);
    m.insert(QStringLiteral("minImproveMs"), m_set.minImproveMs);
    m.insert(QStringLiteral("cooldownSec"), m_set.cooldownSec);
    m.insert(QStringLiteral("maxSwitchesPerHour"), m_set.maxSwitchesPerHour);
    return m;
}

QVariantMap RouteEngine::controlStatus() const
{
    Env env;
    env.engineAvailable = systemAvailable();
    env.isAdmin = m_admin;
    QVariantMap m;
    for (const char *k : kBoolKeys) m.insert(QString::fromLatin1(k), QString::fromStdString(vx::route::controlStatus(k, m_set, env)));
    return m;
}

QVariantMap RouteEngine::game() const
{
    const GameProfile &g = builtinGames().front();
    QVariantMap m;
    m.insert(QStringLiteral("id"), QString::fromStdString(g.id));
    m.insert(QStringLiteral("name"), QString::fromStdString(g.name));
    const QString exe = gameExePath(QString::fromStdString(g.id));
    const bool hasUri = isAllowedLaunchUri(g.launchUri);
    m.insert(QStringLiteral("exePath"), exe);
    m.insert(QStringLiteral("launchConfigured"), !exe.isEmpty() || hasUri);
    m.insert(QStringLiteral("launchMethod"), !exe.isEmpty() ? tr("Executável configurado") : (hasUri ? tr("Protocolo oficial do Epic Games Launcher") : tr("Não configurado")));
    m.insert(QStringLiteral("support"), (!exe.isEmpty() || hasUri) ? QStringLiteral("Monitoring only") : QStringLiteral("Not configured"));
    m.insert(QStringLiteral("compat"), tr("Compatibilidade com o anti-cheat: não testada no Windows."));
    m.insert(QStringLiteral("running"), m_pid != 0);
    m.insert(QStringLiteral("pid"), static_cast<uint>(m_pid));
    m.insert(QStringLiteral("processPath"), m_exePath);
    return m;
}

QVariantList RouteEngine::sessionLog() const
{
    QVariantList out;
    const auto &log = m_machine.log();
    int n = 0;
    for (auto it = log.rbegin(); it != log.rend() && n < 100; ++it, ++n) {
        QVariantMap m;
        m.insert(QStringLiteral("time"), clockText(it->tsMs));
        m.insert(QStringLiteral("from"), QString::fromLatin1(sessionStateName(it->from)));
        m.insert(QStringLiteral("to"), QString::fromLatin1(sessionStateName(it->to)));
        m.insert(QStringLiteral("reason"), QString::fromStdString(it->reason));
        m.insert(QStringLiteral("result"), QString::fromStdString(it->result));
        out.push_back(m);
    }
    return out;
}

QVariantList RouteEngine::managedRoutes() const
{
    QVariantList out;
    for (const auto &r : m_ledger.routes()) {
        QVariantMap m = routeToMap(r);
        m.insert(QStringLiteral("createdAt"), clockText(r.createdAtMs));
        out.push_back(m);
    }
    return out;
}

QVariantMap RouteEngine::relay() const
{
    QVariantMap m;
    m.insert(QStringLiteral("configured"), false);
    m.insert(QStringLiteral("state"), QStringLiteral("Relay Network: not configured"));
    m.insert(QStringLiteral("text"), tr("Ainda não existem relays VYTRIX reais. Requer infraestrutura de servidores (relays, manifesto assinado e túnel WireGuard). Nenhuma cidade ou latência é apresentada sem relay operacional."));
    return m;
}

QString RouteEngine::perAppText() const
{
    return tr("Routing exclusivo por aplicação: indisponível (requer driver WFP assinado). Uma rota por IP também afeta outros programas que falem com o mesmo destino.");
}

QString RouteEngine::gameExePath(const QString &gameId) const
{
    QSettings qs;
    const QString p = qs.value(QStringLiteral("routing/gameExe/") + gameId).toString();
    return (!p.isEmpty() && QFileInfo::exists(p)) ? p : QString();
}

void RouteEngine::markChanged() { emit changed(); }

// ---------------------------------------------------------------------------------------- definições

void RouteEngine::loadSettings()
{
    QSettings qs;
    qs.beginGroup(QStringLiteral("routing"));
    std::map<std::string, std::string> m;
    for (const QString &k : qs.childKeys()) m[k.toStdString()] = qs.value(k).toString().toStdString();
    qs.endGroup();
    m_set = settingsFromMap(m);
}

void RouteEngine::saveSettings()
{
    QSettings qs;
    qs.beginGroup(QStringLiteral("routing"));
    for (const auto &kv : settingsToMap(m_set)) qs.setValue(QString::fromStdString(kv.first), QString::fromStdString(kv.second));
    qs.endGroup();
    qs.sync();
}

bool RouteEngine::setSetting(const QString &key, const QVariant &value)
{
    auto map = settingsToMap(m_set);
    const std::string k = key.toStdString();
    if (k == "schemaVersion" || map.find(k) == map.end()) return false;
    map[k] = value.toString().toStdString();
    m_set = settingsFromMap(map);
    m_switch.setConfig(toSwitchConfig(m_set));
    saveSettings();
    if (k == "manualLock")
        addEvent(QStringLiteral("manual"), m_set.manualLock ? tr("Manual Lock ativado") : tr("Manual Lock desativado"), tr("Alteração manual nas definições."));
    if (!m_set.liveMonitoring && m_ambient && !inSession()) {
        m_ambient = false; m_targetIp.clear(); m_targetInfo.clear(); m_paths.clear(); m_candidates.clear();
        m_currentStats.clear(); m_series.clear(); m_roundCount = 0;
    }
    emit settingsChanged();
    markChanged();
    return true;
}

void RouteEngine::notify(bool success, const QString &title, const QString &message)
{
    if (m_set.notifications || !success) emit operationFinished(success, title, message);
}

// ---------------------------------------------------------------------------------------- persistência

void RouteEngine::loadLedger()
{
    QFile f(m_dir + QStringLiteral("/managed-routes.txt"));
    if (!f.open(QIODevice::ReadOnly)) return;
    std::string err;
    RouteLedger l;
    if (l.fromText(QString::fromUtf8(f.readAll()).toStdString(), err)) m_ledger = l;
    else addEvent(QStringLiteral("error"), tr("Ledger de rotas inválido"), QString::fromStdString(err));
}

void RouteEngine::saveLedger()
{
    QSaveFile f(m_dir + QStringLiteral("/managed-routes.txt"));
    if (!f.open(QIODevice::WriteOnly)) return;
    f.write(QByteArray::fromStdString(m_ledger.toText()));
    f.commit();
}

void RouteEngine::saveHistory()
{
    QJsonArray a;
    for (const QVariant &v : m_history) a.append(QJsonObject::fromVariantMap(v.toMap()));
    QSaveFile f(m_dir + QStringLiteral("/route-history.json"));
    if (f.open(QIODevice::WriteOnly)) { f.write(QJsonDocument(a).toJson(QJsonDocument::Compact)); f.commit(); }
    m_historyDirty = false;
}

void RouteEngine::addEvent(const QString &kind, const QString &title, const QString &detail, const QString &before, const QString &after)
{
    QVariantMap e;
    e.insert(QStringLiteral("ts"), QVariant::fromValue<qlonglong>(nowMs()));
    e.insert(QStringLiteral("time"), QDateTime::currentDateTime().toString(QStringLiteral("dd/MM HH:mm:ss")));
    e.insert(QStringLiteral("kind"), kind);
    e.insert(QStringLiteral("title"), title);
    e.insert(QStringLiteral("detail"), detail);
    e.insert(QStringLiteral("before"), before);
    e.insert(QStringLiteral("after"), after);
    m_history.push_back(e);
    while (m_history.size() > 300) m_history.removeFirst();
    m_historyDirty = true;
}

void RouteEngine::clearHistory()
{
    m_history.clear();
    saveHistory();
    markChanged();
}

void RouteEngine::reconcileOnStart()
{
    if (m_ledger.empty()) return;
    addEvent(QStringLiteral("restore"), tr("Rotas geridas pendentes"), tr("Foram encontradas %1 rota(s) de uma sessão anterior.").arg(m_ledger.routes().size()));
    if (m_admin) startRestore(tr("Reconciliação no arranque"), false);
    else notify(false, tr("Rotas geridas pendentes"), tr("Existem rotas do VYTRIX por restaurar. Abre o VYTRIX como administrador e usa «Restaurar rota anterior»."));
    markChanged();
}

// ---------------------------------------------------------------------------------------- máquina de estados

void RouteEngine::go(SessionState to, const QString &reason, const QString &result)
{
    if (m_ambient || m_testOnly) return;   // sem sessão de jogo não há máquina de estados
    if (!m_machine.go(to, reason.toStdString(), nowMs(), result.toStdString())) return;
    markChanged();
}

bool RouteEngine::inSession() const
{
    const SessionState s = m_machine.state();
    return s != SessionState::Idle && s != SessionState::LaunchingGame && s != SessionState::DetectingGameProcess &&
           s != SessionState::RestoringRoute && s != SessionState::Error && m_pid != 0;
}

bool RouteEngine::gameDetectionActive() const
{
    return m_set.autoGameDetection && (m_set.autoOptimize || m_set.smartRouteEngine) && systemAvailable();
}

bool RouteEngine::measuringWanted() const
{
    const SessionState s = m_machine.state();
    const bool session = s == SessionState::MeasuringDirectRoute || s == SessionState::MeasuringRelayCandidates ||
                         s == SessionState::SelectingRoute || s == SessionState::Monitoring || s == SessionState::RouteDegraded ||
                         s == SessionState::DirectOnly;
    return !m_targetIp.isEmpty() && (session || m_ambient);
}

// ---------------------------------------------------------------------------------------- tick

void RouteEngine::tick()
{
    ++m_secs;
    ++m_secsSinceRound;
    if (!systemAvailable()) return;
    const SessionState st = m_machine.state();

    // jogo terminou? (mesmo PID e mesmo instante de criação)
    if (m_pid != 0 && st != SessionState::RestoringRoute && st != SessionState::Idle && !m_ambient) {
        if (!sameProcessAlive(m_pid, m_ctime)) { endSession(tr("O jogo terminou.")); return; }
    }

    // à espera do processo do jogo
    if (st == SessionState::DetectingGameProcess) {
        ++m_launchWaitSecs;
        if (m_launchWaitSecs > 180) {
            addEvent(QStringLiteral("game"), tr("Jogo não detetado"), tr("O processo do jogo não apareceu em 3 minutos."));
            go(SessionState::Idle, tr("Processo do jogo não detetado."), QStringLiteral("timeout"));
            m_gameId.clear();
            markChanged();
            return;
        }
        if (!m_scanWatch.isRunning() && m_secs % 2 == 0) startScan();
    } else if (st == SessionState::Idle && gameDetectionActive() && m_secs % 3 == 0 && !m_scanWatch.isRunning()) {
        if (m_gameId.isEmpty()) m_gameId = QString::fromStdString(builtinGames().front().id);
        startScan();
    } else if (inSession() && !m_scanWatch.isRunning() && m_secs % 20 == 0) {
        startScan();   // atualiza endpoints TCP observados
    }

    // monitorização contínua sem jogo
    if (st == SessionState::Idle && !m_testOnly) {
        if (m_set.smartRouteEngine && m_set.liveMonitoring && !m_ambient && m_targetIp.isEmpty() && !m_targetWatch.isRunning() && m_secs % 5 == 0) {
            m_ambient = true;
            m_gameId = QString::fromStdString(builtinGames().front().id);
            startTargetSelection();
        }
    }
    if (st == SessionState::Unavailable && m_pid != 0 && m_secs % 30 == 0 && !m_targetWatch.isRunning()) {
        go(SessionState::DiscoveringEndpoints, tr("Nova tentativa de identificar destinos."));
        startTargetSelection();
    }

    // medições
    const int interval = std::max(2, m_set.intervalSec);
    if (measuringWanted() && !m_roundWatch.isRunning() && !m_applyWatch.isRunning() && !m_restoreWatch.isRunning() && m_secsSinceRound >= interval)
        startRound();
}

// ---------------------------------------------------------------------------------------- jogo

void RouteEngine::pickGameExecutable(const QString &gameId)
{
    if (!findGame(gameId.toStdString())) return;
    const QString path = QFileDialog::getOpenFileName(nullptr, tr("Localizar o executável ou launcher do jogo"), QString(), tr("Executáveis (*.exe)"));
    if (path.isEmpty()) return;
    if (!path.endsWith(QStringLiteral(".exe"), Qt::CaseInsensitive) || !QFileInfo(path).isFile()) {
        notify(false, tr("Jogo"), tr("Escolhe um ficheiro .exe válido."));
        return;
    }
    QSettings qs;
    qs.setValue(QStringLiteral("routing/gameExe/") + gameId, QDir::toNativeSeparators(path));
    addEvent(QStringLiteral("manual"), tr("Executável configurado"), QFileInfo(path).fileName());
    markChanged();
}

void RouteEngine::play(const QString &gameId)
{
    const GameProfile *g = findGame(gameId.toStdString());
    if (!g) { notify(false, tr("Jogar"), tr("Jogo desconhecido.")); return; }
    if (!systemAvailable()) { notify(false, tr("Jogar"), tr("Só disponível no Windows.")); return; }
    if (m_machine.state() == SessionState::Error) m_machine.go(SessionState::Idle, "reset após erro", nowMs());
    if (m_machine.state() != SessionState::Idle) { notify(false, tr("Jogar"), tr("Já existe uma sessão em curso.")); return; }

    const QString exe = gameExePath(gameId);
    const bool automatic = m_set.autoOptimize || m_set.smartRouteEngine;
    if (automatic) { m_ambient = false; m_testOnly = false; }
    if (automatic) go(SessionState::LaunchingGame, tr("Clique em Jogar."));

    bool launched = false;
    if (!exe.isEmpty()) {
        launched = QProcess::startDetached(exe, QStringList(), QFileInfo(exe).absolutePath());
    } else if (isAllowedLaunchUri(g->launchUri)) {
        launched = QDesktopServices::openUrl(QUrl(QString::fromStdString(g->launchUri)));
    } else {
        notify(false, tr("Jogar"), tr("Nenhum executável configurado. Localiza o jogo ou o launcher."));
        if (automatic) go(SessionState::Idle, tr("Sem alvo de lançamento."), QStringLiteral("erro"));
        return;
    }
    if (!launched) {
        notify(false, tr("Jogar"), tr("Não foi possível iniciar o jogo."));
        if (automatic) go(SessionState::Error, tr("Falha ao lançar."), QStringLiteral("erro"));
        return;
    }
    addEvent(QStringLiteral("game"), tr("Jogo iniciado pelo VYTRIX"), QString::fromStdString(g->name));
    if (!automatic) {
        notify(true, tr("Jogar"), tr("Jogo iniciado sem routing: a Optimização automática está desligada nas Settings."));
        markChanged();
        return;
    }
    m_gameId = gameId;
    m_launchWaitSecs = 0;
    go(SessionState::DetectingGameProcess, tr("A aguardar o processo do jogo."));
    notify(true, tr("Jogar"), tr("A iniciar %1…").arg(QString::fromStdString(g->name)));
}

void RouteEngine::startScan()
{
    if (m_scanWatch.isRunning() || m_gameId.isEmpty()) return;
    const QString id = m_gameId;
    m_scanWatch.setFuture(QtConcurrent::run([id] { return scanWorker(id); }));
}

void RouteEngine::onScanFinished()
{
    const QVariantMap r = m_scanWatch.result();
    const SessionState st = m_machine.state();
    const bool found = r.value(QStringLiteral("found")).toBool();
    if (found && (st == SessionState::Idle || st == SessionState::DetectingGameProcess)) {
        if (m_ambient) {   // um jogo real tem prioridade sobre a monitorização sem jogo
            m_ambient = false; m_targetIp.clear(); m_targetInfo.clear(); m_paths.clear(); m_candidates.clear(); m_roundCount = 0;
        }
        m_testOnly = false;
        m_pid = r.value(QStringLiteral("pid")).toUInt();
        m_ctime = r.value(QStringLiteral("ctime")).toULongLong();
        m_exePath = r.value(QStringLiteral("path")).toString();
        m_observed = r.value(QStringLiteral("endpoints")).toList();
        m_sessionStartMs = nowMs();
        m_currentId = QStringLiteral("direct");
        m_directLuid = 0;
        m_switch.reset();
        m_bestMedianSeen = -1;
        m_recommendation.clear();
        m_series.clear(); m_hops.clear(); m_currentStats.clear(); m_candidates.clear(); m_paths.clear(); m_roundCount = 0;
        if (st == SessionState::Idle) go(SessionState::DetectingGameProcess, tr("Jogo já em execução."));
        addEvent(QStringLiteral("game"), tr("Jogo detetado"), tr("PID %1 — %2").arg(m_pid).arg(QFileInfo(m_exePath).fileName()));
        go(SessionState::DiscoveringEndpoints, tr("Processo validado (PID, caminho e instante de criação)."));
        startTargetSelection();
    } else if (found && inSession()) {
        m_observed = r.value(QStringLiteral("endpoints")).toList();
    } else if (!found && st == SessionState::Idle && !m_ambient) {
        m_gameId.clear();
    }
    markChanged();
}

void RouteEngine::startTargetSelection()
{
    if (m_targetWatch.isRunning()) return;
    const QString id = m_gameId.isEmpty() ? QString::fromStdString(builtinGames().front().id) : m_gameId;
    const QString region = m_set.region.empty() ? QStringLiteral("auto") : QString::fromStdString(m_set.region);
    m_targetWatch.setFuture(QtConcurrent::run([id, region] { return targetWorker(id, region); }));
    markChanged();
}

void RouteEngine::onTargetSelected()
{
    const QVariantMap r = m_targetWatch.result();
    const bool wasTest = m_testOnly;
    if (!r.value(QStringLiteral("ok")).toBool()) {
        const QString err = r.value(QStringLiteral("error")).toString();
        m_statusLine = err;
        if (m_ambient) { m_ambient = false; }
        if (inSession() || m_machine.state() == SessionState::DiscoveringEndpoints) go(SessionState::Unavailable, err, QStringLiteral("sem destino"));
        if (wasTest) { m_testOnly = false; notify(false, tr("Test Route"), err); }
        markChanged();
        return;
    }
    m_targetHost = r.value(QStringLiteral("host")).toString();
    m_targetIp = r.value(QStringLiteral("ip")).toString();
    QVariantMap t;
    t.insert(QStringLiteral("host"), m_targetHost);
    t.insert(QStringLiteral("ip"), m_targetIp);
    t.insert(QStringLiteral("label"), r.value(QStringLiteral("label")));
    t.insert(QStringLiteral("region"), r.value(QStringLiteral("region")));
    t.insert(QStringLiteral("category"), QStringLiteral("destino de diagnóstico"));
    t.insert(QStringLiteral("explain"), tr("Endpoint de diagnóstico publicado pelo fabricante. Não é o servidor da próxima partida."));
    t.insert(QStringLiteral("sessionServer"), tr("Servidor da sessão não identificado"));
    t.insert(QStringLiteral("tested"), r.value(QStringLiteral("tested")));
    m_targetInfo = t;
    m_statusLine.clear();
    m_secsSinceRound = 1000;
    go(SessionState::MeasuringDirectRoute, tr("Destino de diagnóstico: %1 (%2).").arg(m_targetHost, m_targetIp));
    if (wasTest) { startRound(); traceNow(); }
    else if (m_ambient) { traceNow(); }
    markChanged();
}

void RouteEngine::stopSession()
{
    if (m_testOnly) { m_testOnly = false; }
    if (m_ambient && !inSession()) {
        m_ambient = false; m_targetIp.clear(); m_targetInfo.clear(); m_paths.clear(); m_candidates.clear(); m_currentStats.clear(); m_series.clear();
        markChanged();
        return;
    }
    if (m_machine.state() == SessionState::Idle) return;
    endSession(tr("Parado pela utilizadora."));
}

void RouteEngine::endSession(const QString &reason)
{
    m_cancelTrace = true;
    addEvent(QStringLiteral("game"), tr("Sessão terminada"), reason);
    if (!m_ledger.empty() && (m_set.restoreOnGameExit || reason.contains(QStringLiteral("utilizadora")))) {
        startRestore(reason, true);
        return;
    }
    go(SessionState::RestoringRoute, reason);
    go(SessionState::Idle, tr("Nada a restaurar."), QStringLiteral("ok"));
    m_pid = 0; m_ctime = 0; m_exePath.clear(); m_gameId.clear(); m_targetIp.clear(); m_targetInfo.clear(); m_observed.clear();
    m_paths.clear(); m_candidates.clear(); m_currentStats.clear(); m_series.clear(); m_recommendation.clear(); m_roundCount = 0;
    m_currentId = QStringLiteral("direct");
    m_switch.reset();
    markChanged();
}

// ---------------------------------------------------------------------------------------- medições

RouteEngine::Path *RouteEngine::pathById(const QString &id)
{
    for (auto &p : m_paths) if (p.id == id) return &p;
    return nullptr;
}

const RouteEngine::Path *RouteEngine::pathById(const QString &id) const
{
    for (const auto &p : m_paths) if (p.id == id) return &p;
    return nullptr;
}

Limits RouteEngine::limits() const
{
    Limits l;
    l.minSamples = m_set.minSamples;
    l.maxLossPct = m_set.maxLossPct;
    l.maxJitterMs = m_set.maxJitterMs;
    return l;
}

void RouteEngine::rebuildPaths()
{
    const auto ifaces = listInterfaces();
    // interface que o Windows usaria sem rotas VYTRIX
    if (m_directLuid == 0) {
        const auto br = vx::net::bestRoute(m_targetIp.toStdString());
        if (br.ok) m_directLuid = luidFromIndex(br.ifIndex);
    }
    std::vector<Path> next;
    auto carry = [this](Path &np) {
        if (const Path *old = pathById(np.id)) {
            np.window = old->window; np.roundBad = old->roundBad; np.evidence = old->evidence;
            np.evidenceText = old->evidenceText; np.updatedMs = old->updatedMs;
        }
    };
    Path direct;
    direct.id = QStringLiteral("direct");
    direct.mode = PathMode::Direct;
    direct.isDirectDefault = true;
    direct.label = tr("Ligação direta");
    for (const auto &i : ifaces) if (i.luid == m_directLuid) { direct.iface = i; direct.label = tr("Ligação direta — %1").arg(QString::fromStdString(i.name)); }
    carry(direct);
    next.push_back(direct);
    if (m_set.preferLocalInterface) {
        for (const auto &i : ifaces) {
            if (i.luid == m_directLuid || i.gateway.empty() || i.ipv4.empty()) continue;
            if (i.looksVirtualOrVpn) continue;   // VPN/túneis só se a utilizadora os escolher explicitamente (fora do âmbito automático)
            Path p;
            p.id = QStringLiteral("if:") + QString::fromStdString(i.guid);
            p.mode = PathMode::LocalInterface;
            p.iface = i;
            p.label = tr("Interface local — %1").arg(QString::fromStdString(i.name));
            carry(p);
            next.push_back(p);
        }
    }
    m_paths = next;
    if (!pathById(m_currentId)) m_currentId = QStringLiteral("direct");
}

PathMetrics RouteEngine::metricsFor(const Path &p) const
{
    PathMetrics m;
    m.id = p.id.toStdString();
    m.label = p.label.toStdString();
    m.mode = p.mode;
    const std::vector<vx::net::Sample> v(p.window.begin(), p.window.end());
    const vx::net::Summary s = vx::net::summarize(v);
    m.samples = static_cast<int>(s.sent);
    m.received = static_cast<int>(s.received);
    if (s.hasRtt) {
        m.medianMs = s.medianMs;
        m.p95Ms = s.p95Ms;
        m.jitterMs = s.received > 1 ? s.jitterMs : -1;
    }
    m.lossPct = s.sent ? s.lossPct : -1;
    if (p.roundBad.size() >= 3) {
        int good = 0, total = 0;
        for (auto it = p.roundBad.rbegin(); it != p.roundBad.rend() && total < 10; ++it, ++total) if (!*it) ++good;
        m.stabilityPct = 100.0 * good / total;
    }
    m.measuredOnRealPath = p.evidence;
    m.switchRisk = (p.id != m_currentId && p.mode == PathMode::LocalInterface) ? 1 : 0;
    return m;
}

void RouteEngine::startRound()
{
    if (m_roundWatch.isRunning() || m_targetIp.isEmpty()) return;
    if (m_roundCount % 10 == 0 || m_paths.empty()) rebuildPaths();
    QVariantList list;
    for (const auto &p : m_paths) {
        QVariantMap m;
        m.insert(QStringLiteral("id"), p.id);
        m.insert(QStringLiteral("sourceIp"), QString::fromStdString(p.iface.ipv4));
        m.insert(QStringLiteral("luid"), QVariant::fromValue<qulonglong>(p.iface.luid));
        // o caminho atualmente em uso mede-se sem origem forçada (é o que o jogo viveria)
        m.insert(QStringLiteral("unbound"), p.id == m_currentId);
        list.push_back(m);
    }
    m_secsSinceRound = 0;
    const QString ip = m_targetIp;
    m_roundWatch.setFuture(QtConcurrent::run([ip, list] { return roundWorker(ip, list, 4, 1200); }));
}

void RouteEngine::onRoundFinished()
{
    const QVariantMap r = m_roundWatch.result();
    if (m_targetIp.isEmpty()) return;   // a sessão terminou entretanto
    const qint64 now = nowMs();
    ++m_roundCount;
    const quint64 routeLuid = r.value(QStringLiteral("routeLuid")).toULongLong();
    const QString routeHop = r.value(QStringLiteral("routeNextHop")).toString();

    for (const QVariant &rv : r.value(QStringLiteral("results")).toList()) {
        const QVariantMap row = rv.toMap();
        Path *p = pathById(row.value(QStringLiteral("id")).toString());
        if (!p) continue;
        int bad = 0;
        for (const QVariant &sv : row.value(QStringLiteral("samples")).toList()) {
            const double ms = sv.toDouble();
            if (ms < 0) { p->window.push_back(std::nullopt); ++bad; }
            else p->window.push_back(ms);
            while (static_cast<int>(p->window.size()) > kWindow) p->window.pop_front();
        }
        p->roundBad.push_back(bad > 0);
        while (p->roundBad.size() > 20) p->roundBad.pop_front();
        p->updatedMs = now;
        const int received = row.value(QStringLiteral("received")).toInt();
        if (p->id == m_currentId) {
            const quint64 expected = p->isDirectDefault ? m_directLuid : p->iface.luid;
            p->evidence = routeLuid != 0 && expected != 0 && routeLuid == expected;
            p->evidenceText = p->evidence ? tr("A tabela de rotas do Windows confirma esta interface (%1).").arg(routeHop.isEmpty() ? tr("on-link") : routeHop)
                                          : tr("A tabela de rotas do Windows não confirma esta interface.");
        } else {
            const quint64 delta = row.value(QStringLiteral("outDelta")).toULongLong();
            const bool counters = row.value(QStringLiteral("haveCounters")).toBool() && received > 0 && delta >= static_cast<quint64>(received) * 50;
            p->evidence = counters;
            p->evidenceText = counters ? tr("Medido com origem nesta interface; os contadores da interface subiram %1 B (indicativo).").arg(delta)
                                       : tr("Não foi possível confirmar que as sondas saíram por esta interface.");
        }
    }

    if (m_paths.empty() == false) {
        recomputeCurrent();
        rebuildCandidates();
    }

    if (!m_ambient && !m_testOnly) {
        const SessionState st = m_machine.state();
        const Path *direct = pathById(QStringLiteral("direct"));
        const bool enough = direct && static_cast<int>(direct->window.size()) >= m_set.minSamples;
        if (st == SessionState::MeasuringDirectRoute && enough) {
            go(SessionState::SelectingRoute, tr("Amostras suficientes na ligação direta."));
            const Path *cur = pathById(m_currentId);
            if (cur) { const auto s = vx::net::summarize(std::vector<vx::net::Sample>(cur->window.begin(), cur->window.end())); if (s.hasRtt) m_bestMedianSeen = s.medianMs; }
            addEvent(QStringLiteral("measure"), tr("Nova rota medida"), tr("%1 caminho(s) avaliado(s) para %2.").arg(m_paths.size()).arg(m_targetHost));
            evaluate(now);
            go(m_recommendation.isEmpty() ? SessionState::DirectOnly : SessionState::Monitoring,
               m_recommendation.isEmpty() ? tr("Sem alternativa melhor.") : tr("Existe uma alternativa recomendada."));
        } else if (st == SessionState::Monitoring || st == SessionState::DirectOnly || st == SessionState::RouteDegraded) {
            evaluate(now);
        }
    } else {
        evaluate(now);   // só recomendação
    }
    if (m_testOnly) { m_testOnly = false; notify(true, tr("Test Route"), tr("Medição concluída. Nada foi alterado.")); }
    markChanged();
}

void RouteEngine::recomputeCurrent()
{
    const Path *cur = pathById(m_currentId);
    if (!cur) return;
    const std::vector<vx::net::Sample> v(cur->window.begin(), cur->window.end());
    QVariantMap m = summaryToMap(vx::net::summarize(v));
    m.insert(QStringLiteral("updatedAt"), clockText(cur->updatedMs));
    m.insert(QStringLiteral("method"), QStringLiteral("ICMP"));
    m.insert(QStringLiteral("evidence"), cur->evidenceText);
    m_currentStats = m;
    QVariantList series;
    const int n = static_cast<int>(cur->window.size());
    for (int i = std::max(0, n - kSeries); i < n; ++i) series.push_back(cur->window[static_cast<size_t>(i)] ? *cur->window[static_cast<size_t>(i)] : -1.0);
    m_series = series;
}

void RouteEngine::rebuildCandidates()
{
    const Limits lim = limits();
    std::vector<PathMetrics> all;
    for (const auto &p : m_paths) all.push_back(metricsFor(p));
    const Choice ch = chooseBest(all, lim, m_currentId.toStdString());
    QVariantList out;
    for (size_t i = 0; i < m_paths.size(); ++i) {
        const Path &p = m_paths[i];
        const PathMetrics &m = all[i];
        const Eligibility e = checkEligibility(m, lim);
        QVariantMap c;
        c.insert(QStringLiteral("id"), p.id);
        c.insert(QStringLiteral("label"), p.label);
        c.insert(QStringLiteral("mode"), QString::fromLatin1(pathModeName(p.mode)));
        const bool isCurrent = p.id == m_currentId;
        QString state = isCurrent ? QStringLiteral("Selected")
                      : (e == Eligibility::Eligible ? QStringLiteral("Standby")
                      : (e == Eligibility::InsufficientSamples ? QStringLiteral("Insufficient samples") : QStringLiteral("Unavailable")));
        c.insert(QStringLiteral("state"), state);
        c.insert(QStringLiteral("eligibility"), QString::fromLatin1(eligibilityText(e)));
        double sc = -1;
        for (const auto &rk : ch.ranking) if (rk.id == m.id && rk.eligibility == Eligibility::Eligible) sc = rk.score;
        c.insert(QStringLiteral("score"), sc);
        c.insert(QStringLiteral("samples"), m.samples);
        c.insert(QStringLiteral("hasRtt"), m.p95Ms >= 0);
        c.insert(QStringLiteral("medianMs"), m.medianMs);
        c.insert(QStringLiteral("p95Ms"), m.p95Ms);
        c.insert(QStringLiteral("jitterMs"), m.jitterMs);
        c.insert(QStringLiteral("lossPct"), m.lossPct);
        c.insert(QStringLiteral("updatedAt"), p.updatedMs ? clockText(p.updatedMs) : QString());
        c.insert(QStringLiteral("iface"), QString::fromStdString(p.iface.name));
        c.insert(QStringLiteral("gateway"), QString::fromStdString(p.iface.gateway));
        c.insert(QStringLiteral("sourceIp"), QString::fromStdString(p.iface.ipv4));
        c.insert(QStringLiteral("evidence"), p.evidenceText);
        c.insert(QStringLiteral("canApply"), p.mode == PathMode::LocalInterface && !p.iface.gateway.empty());
        c.insert(QStringLiteral("method"), QStringLiteral("ICMP"));
        out.push_back(c);
    }
    m_candidates = out;
}

void RouteEngine::evaluate(qint64 now)
{
    const Path *cur = pathById(m_currentId);
    if (!cur) return;
    const Limits lim = limits();
    std::vector<PathMetrics> all;
    for (const auto &p : m_paths) all.push_back(metricsFor(p));
    const PathMetrics cm = metricsFor(*cur);
    const bool curHasData = cm.p95Ms >= 0 && cm.samples >= lim.minSamples;
    if (curHasData && (m_bestMedianSeen < 0 || cm.medianMs < m_bestMedianSeen)) m_bestMedianSeen = cm.medianMs;
    bool degraded = false;
    if (curHasData) {
        degraded = cm.lossPct > lim.maxLossPct || (cm.jitterMs >= 0 && cm.jitterMs > lim.maxJitterMs) ||
                   (m_bestMedianSeen > 0 && cm.p95Ms > 1.6 * m_bestMedianSeen && cm.p95Ms - m_bestMedianSeen > 15.0);
    }
    const Choice ch = chooseBest(all, lim, m_currentId.toStdString());

    WindowObservation o;
    o.nowMs = now;
    o.currentId = m_currentId.toStdString();
    o.currentP95 = curHasData && cm.p95Ms > 0 ? cm.p95Ms : (cm.samples >= lim.minSamples && cm.received == 0 ? 1000.0 : -1.0);
    o.currentDegraded = degraded;
    o.bestId = ch.bestId;
    for (const auto &m : all) if (m.id == ch.bestId) o.bestP95 = m.p95Ms;
    o.bestDisruptive = !ch.bestId.empty() && ch.bestId != o.currentId;   // trocar de interface muda o IP de origem/NAT
    o.sessionActive = inSession() && !m_ambient;
    o.criticalFault = false;
    const Decision d = m_switch.observe(o);

    // transições de saúde
    const SessionState st = m_machine.state();
    if (!m_ambient && !m_testOnly) {
        if (degraded && (st == SessionState::Monitoring || st == SessionState::DirectOnly))
            { go(SessionState::RouteDegraded, tr("Degradação detetada na rota atual.")); addEvent(QStringLiteral("degraded"), tr("Degradação detetada"), tr("Perda %1 %, jitter %2 ms.").arg(cm.lossPct, 0, 'f', 1).arg(cm.jitterMs, 0, 'f', 1)); }
        else if (!degraded && st == SessionState::RouteDegraded)
            go(SessionState::Monitoring, tr("A rota recuperou."));
    }

    // recomendação visível (nunca confundida com rota ativa)
    const Path *best = pathById(QString::fromStdString(ch.bestId));
    const bool hasAlt = best && best->id != m_currentId && (d.action == Action::Recommend || d.action == Action::Defer || d.action == Action::Blocked || d.action == Action::Switch || !d.targetId.empty());
    if (hasAlt) {
        QVariantMap rec;
        rec.insert(QStringLiteral("candidateId"), best->id);
        rec.insert(QStringLiteral("label"), best->label);
        rec.insert(QStringLiteral("action"), QString::fromLatin1(actionName(d.action)));
        rec.insert(QStringLiteral("reason"), QString::fromStdString(d.reason));
        rec.insert(QStringLiteral("improvement"), tr("p95 %1 ms → %2 ms").arg(o.currentP95, 0, 'f', 0).arg(o.bestP95, 0, 'f', 0));
        rec.insert(QStringLiteral("disruptive"), true);
        rec.insert(QStringLiteral("canApply"), best->mode == PathMode::LocalInterface && m_admin && m_set.preferLocalInterface && !m_ambient);
        m_recommendation = rec;
    } else if (d.action == Action::Stay && d.targetId.empty()) {
        m_recommendation.clear();
    }

    // registar mudanças de decisão sem inundar o histórico
    const QString key = QString::fromLatin1(actionName(d.action)) + QString::fromStdString(d.targetId);
    if (d.action != Action::Stay && key != m_lastDecisionText) {
        m_lastDecisionText = key;
        const QString title = d.action == Action::Switch ? tr("Troca proposta")
                            : d.action == Action::Defer ? tr("Mudança adiada para não interromper a partida")
                            : d.action == Action::Blocked ? tr("Troca bloqueada") : tr("Recomendação");
        addEvent(QStringLiteral("proposal"), title, QString::fromStdString(d.reason));
    } else if (d.action == Action::Stay) {
        m_lastDecisionText.clear();
    }

    if (d.action == Action::Switch && best && !m_ambient && m_admin && m_set.preferLocalInterface && m_set.mode == "local" && m_set.autoSwitching &&
        !m_ledger.routes().size() && !busy()) {
        startApply(best->id, m_targetIp, true, QString::fromStdString(d.reason));
    }
    if (!m_ambient && !m_testOnly && st == SessionState::DirectOnly && !m_recommendation.isEmpty())
        go(SessionState::Monitoring, tr("Existe uma alternativa recomendada."));
}

// ---------------------------------------------------------------------------------------- traceroute

void RouteEngine::traceNow()
{
    if (m_traceWatch.isRunning() || m_targetIp.isEmpty()) return;
    m_cancelTrace = false;
    const QString ip = m_targetIp;
    std::atomic<bool> *cancel = &m_cancelTrace;
    m_traceWatch.setFuture(QtConcurrent::run([ip, cancel] { return traceWorker(ip, cancel); }));
}

void RouteEngine::testRoute()
{
    if (!systemAvailable()) { notify(false, tr("Test Route"), tr("Só disponível no Windows.")); return; }
    if (m_roundWatch.isRunning() || m_targetWatch.isRunning()) return;
    if (m_machine.state() == SessionState::Idle && !m_ambient) m_testOnly = true;
    m_gameId = m_gameId.isEmpty() ? QString::fromStdString(builtinGames().front().id) : m_gameId;
    if (m_targetIp.isEmpty()) { startTargetSelection(); return; }
    startRound();
    traceNow();
}

// ---------------------------------------------------------------------------------------- aplicar / restaurar

QVariantMap RouteEngine::previewRoute(const QString &candidateId, const QString &destinationIp) const
{
    QVariantMap out;
    out.insert(QStringLiteral("ok"), false);
    const Path *p = pathById(candidateId);
    if (!p || p->mode != PathMode::LocalInterface) { out.insert(QStringLiteral("error"), tr("Candidato inválido.")); return out; }
    std::string err;
    ManagedRoute r;
    r.destination = destinationIp.toStdString();
    r.ifLuid = p->iface.luid;
    r.nextHop = p->iface.gateway;
    r.metric = 5;
    if (!validateManagedRoute(r, err)) { out.insert(QStringLiteral("error"), QString::fromStdString(err)); return out; }
    bool known = destinationIp == m_targetIp;
    for (const QVariant &v : m_observed) if (v.toMap().value(QStringLiteral("ip")).toString() == destinationIp) known = true;
    if (!known) { out.insert(QStringLiteral("error"), tr("Destino não autorizado.")); return out; }
    out.insert(QStringLiteral("ok"), true);
    out.insert(QStringLiteral("destination"), destinationIp + QStringLiteral("/32"));
    out.insert(QStringLiteral("interface"), QString::fromStdString(p->iface.name));
    out.insert(QStringLiteral("nextHop"), QString::fromStdString(p->iface.gateway));
    out.insert(QStringLiteral("sourceIp"), QString::fromStdString(p->iface.ipv4));
    out.insert(QStringLiteral("metric"), 5);
    out.insert(QStringLiteral("scope"), destinationIp == m_targetIp
        ? tr("Altera só o caminho para o destino de diagnóstico. O servidor da partida NÃO é afetado.")
        : tr("Altera o caminho para este IP observado; outros programas que o usem também serão afetados."));
    out.insert(QStringLiteral("warning"), tr("Mudar de interface altera o IP de origem e o NAT: a partida em curso pode cair. A rota é removida ao fechar o jogo."));
    return out;
}

void RouteEngine::useRoute(const QString &candidateId, const QString &destinationIp)
{
    startApply(candidateId, destinationIp, false, tr("Escolha manual (pré-visualizada e confirmada)."));
}

void RouteEngine::startApply(const QString &candidateId, const QString &destinationIp, bool automatic, const QString &reason)
{
    if (busy()) return;
    auto fail = [this](const QString &why) { notify(false, tr("Rota"), why); addEvent(QStringLiteral("refused"), tr("Troca recusada"), why); markChanged(); };
    if (!systemAvailable()) return fail(tr("Só disponível no Windows."));
    if (!m_admin) return fail(tr("São necessárias permissões de administrador para alterar rotas."));
    if (m_set.manualLock && automatic) return fail(tr("Manual Lock ativo."));
    const QVariantMap pv = previewRoute(candidateId, destinationIp);
    if (!pv.value(QStringLiteral("ok")).toBool()) return fail(pv.value(QStringLiteral("error")).toString());
    const Path *p = pathById(candidateId);
    if (!p) return fail(tr("Candidato inválido."));
    // revalidar a interface (LUID/índice podem ter mudado)
    bool still = false;
    for (const auto &i : listInterfaces()) if (i.luid == p->iface.luid && i.gateway == p->iface.gateway) still = true;
    if (!still) return fail(tr("A interface já não está disponível ou mudou de gateway."));
    for (const auto &e : m_ledger.routes())
        if (e.destination == destinationIp.toStdString()) return fail(tr("Já existe uma rota gerida para este destino. Restaura-a primeiro."));

    ManagedRoute r;
    r.destination = destinationIp.toStdString();
    r.ifLuid = p->iface.luid;
    r.ifIndex = p->iface.index;
    r.nextHop = p->iface.gateway;
    r.metric = 5;
    r.createdAtMs = nowMs();
    r.reason = reason.toStdString();
    std::string err;
    if (!m_ledger.add(r, err)) return fail(QString::fromStdString(err));
    saveLedger();   // snapshot persistente ANTES de tocar na tabela

    const Path *cur = pathById(m_currentId);
    m_pendingBaselineP95 = cur ? metricsFor(*cur).p95Ms : -1;
    m_pendingRoute = r;
    m_pendingAutomatic = automatic;
    m_pendingCandidateId = candidateId;
    if (!m_ambient && !m_testOnly) go(SessionState::SwitchingRoute, reason);
    addEvent(QStringLiteral("switch"), tr("Troca iniciada"), tr("%1 → %2 (%3/32 via %4)").arg(cur ? cur->label : QString(), p->label, destinationIp, QString::fromStdString(r.nextHop)));

    QVariantMap job;
    job.insert(QStringLiteral("route"), routeToMap(r));
    job.insert(QStringLiteral("baselineP95"), m_pendingBaselineP95);
    job.insert(QStringLiteral("minGainMs"), std::max(1.0, m_set.minImproveMs / 2.0));
    job.insert(QStringLiteral("maxLossPct"), m_set.maxLossPct);
    m_applyWatch.setFuture(QtConcurrent::run([job] { return applyWorker(job); }));
    markChanged();
}

void RouteEngine::onApplyFinished()
{
    const QVariantMap r = m_applyWatch.result();
    const qint64 now = nowMs();
    const bool created = r.value(QStringLiteral("created")).toBool();
    const bool ok = created && r.value(QStringLiteral("verified")).toBool() && r.value(QStringLiteral("improved")).toBool() && !r.value(QStringLiteral("rolledBack")).toBool();
    const double after = r.value(QStringLiteral("p95Ms")).toDouble();
    const QString beforeTxt = m_pendingBaselineP95 > 0 ? tr("p95 %1 ms").arg(m_pendingBaselineP95, 0, 'f', 0) : QString();
    const QString afterTxt = after > 0 ? tr("p95 %1 ms").arg(after, 0, 'f', 0) : QString();
    if (!m_ambient && !m_testOnly) go(SessionState::VerifyingRoute, tr("Verificação da rota aplicada."));

    if (ok) {
        m_currentId = m_pendingCandidateId;
        for (auto &p : m_paths) { p.window.clear(); p.roundBad.clear(); p.evidence = false; }
        m_bestMedianSeen = -1;
        m_recommendation.clear();
        m_switch.reset();
        m_switch.recordSwitch(now, true);
        addEvent(QStringLiteral("switch"), tr("Mudança aplicada e verificada"),
                 tr("Tabela de rotas confirmada, tráfego visto nos contadores da interface e destino medido pelo novo caminho."), beforeTxt, afterTxt);
        notify(true, tr("Rota"), tr("Mudança aplicada e verificada (%1 → %2). O servidor da partida não foi alterado.").arg(beforeTxt, afterTxt));
        go(SessionState::Monitoring, tr("Rota verificada."));
    } else {
        const bool rollbackOk = r.value(QStringLiteral("rollbackOk")).toBool();
        if (!created || rollbackOk) {
            m_ledger.remove(m_pendingRoute);
            saveLedger();
        }
        m_switch.recordSwitch(now, false);
        const QString why = r.value(QStringLiteral("error")).toString();
        if (!created || rollbackOk) {
            addEvent(QStringLiteral("rollback"), tr("Mudança recusada — ligação anterior mantida"), why, beforeTxt, afterTxt);
            notify(false, tr("Rota"), tr("Mudança não aplicada: %1. Ligação anterior mantida.").arg(why));
            go(SessionState::Monitoring, tr("Ligação anterior mantida."), QStringLiteral("revertido"));
        } else {
            addEvent(QStringLiteral("error"), tr("Falha ao reverter a rota"), r.value(QStringLiteral("rollbackError")).toString());
            notify(false, tr("Rota"), tr("Não foi possível confirmar o restauro da rota. O snapshot foi mantido: usa «Restaurar rota anterior»."));
            go(SessionState::Error, tr("Restauro por confirmar."), QStringLiteral("erro"));
        }
    }
    markChanged();
}

void RouteEngine::restorePreviousRoute() { startRestore(tr("Restauro pedido pela utilizadora."), false); }

void RouteEngine::stopAllRouting()
{
    m_cancelTrace = true;
    if (m_machine.state() != SessionState::Idle && !m_ambient) endSession(tr("Stop All Routing (utilizadora)."));
    else startRestore(tr("Stop All Routing (utilizadora)."), false);
    if (m_ambient) { m_ambient = false; m_targetIp.clear(); m_targetInfo.clear(); m_paths.clear(); m_candidates.clear(); m_currentStats.clear(); m_series.clear(); }
    markChanged();
}

void RouteEngine::startRestore(const QString &reason, bool endSessionAfter)
{
    if (m_restoreWatch.isRunning()) return;
    if (m_ledger.empty()) {
        if (endSessionAfter) { m_endAfterRestore = true; m_restoreReason = reason; go(SessionState::RestoringRoute, reason); finishRestore(QVariantMap()); }
        else notify(true, tr("Rota"), tr("Não há rotas geridas pelo VYTRIX para restaurar."));
        return;
    }
    if (!m_admin) {
        notify(false, tr("Rota"), tr("São necessárias permissões de administrador para restaurar rotas."));
        if (endSessionAfter) {
            go(SessionState::RestoringRoute, reason);
            go(SessionState::Error, tr("Sem administrador: snapshot mantido."), QStringLiteral("erro"));
            m_pid = 0; m_ctime = 0; m_gameId.clear(); m_targetIp.clear(); m_paths.clear(); m_candidates.clear();
            markChanged();
        }
        return;
    }
    m_endAfterRestore = endSessionAfter;
    m_restoreReason = reason;
    if (endSessionAfter) go(SessionState::RestoringRoute, reason);
    QVariantList routes;
    for (const auto &r : m_ledger.routes()) routes.push_back(routeToMap(r));
    m_restoreWatch.setFuture(QtConcurrent::run([routes] { return restoreWorker(routes); }));
    markChanged();
}

void RouteEngine::finishRestore(const QVariantMap &r)
{
    for (const QVariant &v : r.value(QStringLiteral("removed")).toList()) m_ledger.remove(routeFromMap(v.toMap()));
    saveLedger();
    const QStringList errors = r.value(QStringLiteral("errors")).toStringList();
    const int removed = r.value(QStringLiteral("removed")).toList().size();
    if (removed > 0 || !errors.isEmpty())
        addEvent(QStringLiteral("restore"), errors.isEmpty() ? tr("Restauro concluído") : tr("Restauro parcial"),
                 errors.isEmpty() ? tr("%1 rota(s) removida(s); só rotas criadas pelo VYTRIX.").arg(removed) : errors.join(QStringLiteral("; ")));
    if (errors.isEmpty()) {
        if (removed > 0) notify(true, tr("Rota"), tr("Restauro concluído."));
        m_currentId = QStringLiteral("direct");
        for (auto &p : m_paths) { p.window.clear(); p.roundBad.clear(); }
        m_switch.reset();
    } else {
        notify(false, tr("Rota"), tr("O restauro não ficou completo; o snapshot foi mantido. %1").arg(errors.join(QStringLiteral("; "))));
    }
    if (m_endAfterRestore) {
        m_endAfterRestore = false;
        if (errors.isEmpty()) go(SessionState::Idle, tr("Restauro concluído."));
        else go(SessionState::Error, tr("Restauro por concluir."), QStringLiteral("erro"));
        m_pid = 0; m_ctime = 0; m_exePath.clear(); m_gameId.clear(); m_targetIp.clear(); m_targetInfo.clear(); m_observed.clear();
        m_paths.clear(); m_candidates.clear(); m_currentStats.clear(); m_series.clear(); m_recommendation.clear(); m_roundCount = 0;
        m_currentId = QStringLiteral("direct");
        m_switch.reset();
    }
    markChanged();
}
