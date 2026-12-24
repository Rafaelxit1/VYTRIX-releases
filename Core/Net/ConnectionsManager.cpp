#include "ConnectionsManager.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QThread>
#include <QUuid>
#include <QtConcurrent>

#include <algorithm>

#include "AdapterClass.h"
#include "IpAddr.h"
#include "NetBridge.h"
#include "NetProbe.h"
#include "NetStats.h"
#include "NetworkManager.h"

namespace {

QStringList parseTargets(const QString &text)
{
    QStringList out;
    for (const QString &part : text.split(QRegularExpression(QStringLiteral("[,;\\s]+")), Qt::SkipEmptyParts)) {
        const QString t = part.trimmed();
        // Só hostnames/IPs simples (nenhum texto livre chega às sondas).
        static const QRegularExpression ok(QStringLiteral("^[A-Za-z0-9._:-]{1,253}$"));
        if (ok.match(t).hasMatch() && !out.contains(t) && out.size() < 8) out << t;
    }
    return out;
}

struct Candidate { QString guid, name, type, source; };

// Interfaces elegíveis (spec 5.7): ligadas, com IPv4 e gateway; ignora VPN e virtuais.
std::vector<Candidate> eligibleAdapters(const QVariantList &adapters)
{
    std::vector<Candidate> out;
    for (const QVariant &v : adapters) {
        const QVariantMap a = v.toMap();
        if (!a.value(QStringLiteral("up")).toBool()) continue;
        const std::string desc = a.value(QStringLiteral("description")).toString().toStdString();
        const QString type = a.value(QStringLiteral("type")).toString();
        if (vx::net::looksVpn(desc) || vx::net::looksVirtual(desc) || type == QLatin1String("Túnel / VPN")) continue;
        const QStringList gws = a.value(QStringLiteral("gateway")).toString().split(QStringLiteral(", "), Qt::SkipEmptyParts);
        QString v4gw;
        for (const QString &g : gws) if (vx::net::parseIPv4(g.toStdString())) { v4gw = g; break; }
        const QStringList ips = a.value(QStringLiteral("ipv4")).toString().split(QStringLiteral(", "), Qt::SkipEmptyParts);
        QString src;
        for (const QString &i : ips) if (vx::net::parseIPv4(i.toStdString()) && !i.startsWith(QStringLiteral("169.254."))) { src = i; break; }
        if (v4gw.isEmpty() || src.isEmpty()) continue;
        out.push_back({a.value(QStringLiteral("id")).toString(), a.value(QStringLiteral("name")).toString(), type, src});
    }
    return out;
}

std::vector<vx::net::Sample> pingSeries(const std::string &ip, const std::string &source, int count, int timeoutMs, int gapMs,
                                        const std::atomic<bool> &cancel)
{
    std::vector<vx::net::Sample> s;
    for (int i = 0; i < count && !cancel; ++i) {
        const vx::net::ProbeResult r = vx::net::icmpPing(ip, timeoutMs, source);
        if (r.replied) s.push_back(r.rttMs); else s.push_back(std::nullopt);
        if (i + 1 < count) QThread::msleep(static_cast<unsigned long>(gapMs));
    }
    return s;
}

QVariantMap runAnalysis(const QString &target, const QVariantList &adapters, std::shared_ptr<std::atomic<bool>> cancelPtr,
                        QObject *notify)
{
    const std::atomic<bool> &cancel = *cancelPtr;
    auto progress = [notify](double f, const QString &s) {
        QMetaObject::invokeMethod(notify, "reportProgress", Qt::QueuedConnection, Q_ARG(double, f), Q_ARG(QString, s));
    };
    QVariantMap out;
    out.insert(QStringLiteral("target"), target);
    out.insert(QStringLiteral("measuredAt"), QDateTime::currentDateTime().toString(QStringLiteral("dd/MM/yyyy HH:mm:ss")));

    progress(0.05, QObject::tr("A resolver o destino…"));
    std::vector<std::string> ips; std::string err;
    if (!vx::net::resolveHost(target.toStdString(), ips, err)) {
        out.insert(QStringLiteral("ok"), false); out.insert(QStringLiteral("error"), QString::fromStdString(err)); return out;
    }
    const std::string ip = ips.front();
    out.insert(QStringLiteral("resolvedIp"), QString::fromStdString(ip));

    progress(0.1, QObject::tr("A consultar a rota local…"));
    const vx::net::RouteInfo route = vx::net::bestRoute(ip);
    out.insert(QStringLiteral("routeOk"), route.ok);
    out.insert(QStringLiteral("routeError"), QString::fromStdString(route.error));
    out.insert(QStringLiteral("gateway"), QString::fromStdString(route.nextHop));
    out.insert(QStringLiteral("onLink"), route.ok && route.nextHop.empty());
    out.insert(QStringLiteral("sourceAddress"), QString::fromStdString(route.sourceAddress));
    out.insert(QStringLiteral("metric"), route.metric);
    out.insert(QStringLiteral("routeCount"), vx::net::routeTableSize());
    const QVariantMap adapter = findAdapterByGuid(adapters, QString::fromStdString(route.ifGuid));
    out.insert(QStringLiteral("adapterName"), adapter.value(QStringLiteral("name")).toString());
    out.insert(QStringLiteral("adapterType"), adapter.value(QStringLiteral("type")).toString());
    const std::string adapterDesc = adapter.value(QStringLiteral("description")).toString().toStdString();
    out.insert(QStringLiteral("viaVpn"), vx::net::looksVpn(adapterDesc));
    out.insert(QStringLiteral("viaVirtual"), vx::net::looksVirtual(adapterDesc));
    const bool isGw = !route.nextHop.empty() && route.nextHop == ip;
    out.insert(QStringLiteral("targetKind"), isGw ? QObject::tr("Gateway local")
        : vx::net::isPrivateV4(ip) ? QObject::tr("Endereço da rede local") : QObject::tr("Host ou IP introduzido por ti"));

    // Probes controlados: 12 amostras, 250 ms entre cada, timeout 1 s.
    const bool hasGw = !route.nextHop.empty() && !isGw;
    progress(0.2, QObject::tr("A medir o destino…"));
    const auto tSamples = pingSeries(ip, {}, 12, 1000, 250, cancel);
    std::vector<vx::net::Sample> gSamples;
    if (hasGw) { progress(0.4, QObject::tr("A medir o gateway…")); gSamples = pingSeries(route.nextHop, {}, 12, 1000, 250, cancel); }
    if (cancel) { out.insert(QStringLiteral("ok"), false); out.insert(QStringLiteral("error"), QObject::tr("Análise cancelada.")); return out; }
    const vx::net::Summary ts = vx::net::summarize(tSamples), gs = vx::net::summarize(gSamples);
    out.insert(QStringLiteral("targetStats"), summaryToMap(ts));
    out.insert(QStringLiteral("gatewayStats"), hasGw ? summaryToMap(gs) : QVariantMap());
    QVariantList rtts;
    for (const auto &s : tSamples) rtts.push_back(s ? *s : -1.0);
    out.insert(QStringLiteral("targetSamples"), rtts);
    const vx::net::Diagnosis d = vx::net::diagnose(gs, hasGw, ts);
    QVariantMap dm; dm.insert(QStringLiteral("level"), QString::fromStdString(d.level)); dm.insert(QStringLiteral("text"), QString::fromStdString(d.text));
    out.insert(QStringLiteral("diagnosis"), dm);

    // Comparação de interfaces locais elegíveis (só informativa; nada é alterado).
    QVariantMap cmp;
    const auto cands = eligibleAdapters(adapters);
    const QString currentGuid = QString::fromStdString(route.ifGuid);
    if (cands.size() < 2 || !vx::net::parseIPv4(ip)) {
        cmp.insert(QStringLiteral("state"), QStringLiteral("single"));
        cmp.insert(QStringLiteral("text"), !vx::net::parseIPv4(ip)
            ? QObject::tr("A comparação entre interfaces só está disponível para destinos IPv4.")
            : QObject::tr("Não existe uma segunda ligação local para comparar. O percurso externo é controlado pela rede do operador."));
    } else {
        QVariantList rows;
        std::vector<std::vector<double>> medians(cands.size());
        for (int round = 0; round < 3 && !cancel; ++round) {
            for (size_t i = 0; i < cands.size(); ++i) {
                progress(0.55 + 0.4 * (round * cands.size() + i) / (3.0 * cands.size()), QObject::tr("A comparar %1…").arg(cands[i].name));
                const auto s = pingSeries(ip, cands[i].source.toStdString(), 4, 1000, 150, cancel);
                const vx::net::Summary sm = vx::net::summarize(s);
                medians[i].push_back(sm.hasRtt ? sm.medianMs : 0.0);
            }
        }
        size_t cur = 0;
        for (size_t i = 0; i < cands.size(); ++i) if (cands[i].guid.compare(currentGuid, Qt::CaseInsensitive) == 0) cur = i;
        QString recommendation;
        for (size_t i = 0; i < cands.size(); ++i) {
            QVariantMap row;
            row.insert(QStringLiteral("name"), cands[i].name);
            row.insert(QStringLiteral("type"), cands[i].type);
            row.insert(QStringLiteral("current"), i == cur);
            QVariantList rm; for (double m : medians[i]) rm.push_back(m > 0 ? m : -1.0);
            row.insert(QStringLiteral("rounds"), rm);
            bool better = false;
            if (i != cur && medians[i].size() == 3 && medians[cur].size() == 3) {
                std::vector<vx::net::RoundPair> pairs;
                for (size_t r = 0; r < 3; ++r) pairs.push_back({medians[cur][r], medians[i][r]});
                better = vx::net::sustainedBetter(pairs);
            }
            row.insert(QStringLiteral("better"), better);
            if (better) recommendation = QObject::tr("«%1» respondeu mais depressa em todas as 3 rondas (≥ 5 ms e ≥ 20%). É só uma indicação: o VYTRIX não altera rotas.").arg(cands[i].name);
            rows.push_back(row);
        }
        cmp.insert(QStringLiteral("state"), QStringLiteral("compared"));
        cmp.insert(QStringLiteral("rows"), rows);
        cmp.insert(QStringLiteral("text"), recommendation.isEmpty()
            ? QObject::tr("Nenhuma interface alternativa foi consistentemente melhor. Mantém a ligação atual.") : recommendation);
        cmp.insert(QStringLiteral("caveat"), QObject::tr("Cada interface é medida com origem no seu IP; o Windows pode encaminhar por outra. Resultado indicativo."));
    }
    out.insert(QStringLiteral("comparison"), cmp);
    out.insert(QStringLiteral("ok"), !cancel);
    progress(1.0, QString());
    return out;
}

} // namespace

ConnectionsManager::ConnectionsManager(NetworkManager *network, const QString &dataDir, QObject *parent)
    : QObject(parent), m_network(network), m_dataDir(dataDir)
{
    loadProfiles();
    connect(&m_watcher, &QFutureWatcher<QVariantMap>::finished, this, [this] {
        m_analysis = m_watcher.result();
        const bool ok = m_analysis.value(QStringLiteral("ok")).toBool();
        setBusy(false);
        emit analysisChanged();
        if (!ok) emit operationFinished(false, tr("Connections"), m_analysis.value(QStringLiteral("error")).toString());
    });
    m_traceTimeout.setSingleShot(true);
    connect(&m_traceTimeout, &QTimer::timeout, this, [this] {
        if (m_trace && m_trace->state() != QProcess::NotRunning) {
            m_trace->kill();
            m_traceOutput += tr("\n[interrompido: tempo máximo atingido]\n");
            emit traceChanged();
        }
    });
}

ConnectionsManager::~ConnectionsManager()
{
    *m_cancel = true;
    m_traceTimeout.stop();
    if (m_trace) { m_trace->kill(); m_trace->waitForFinished(1000); }
    m_watcher.waitForFinished();
}

bool ConnectionsManager::loadProfiles()
{
    QFile f(m_dataDir + QStringLiteral("/connections.json"));
    if (!f.exists()) return true;
    if (!f.open(QIODevice::ReadOnly)) return false;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject()) return false;
    for (const QJsonValue &v : doc.object().value(QStringLiteral("profiles")).toArray())
        m_profiles.push_back(v.toObject().toVariantMap());
    return true;
}

bool ConnectionsManager::saveProfiles()
{
    QDir().mkpath(m_dataDir);
    QJsonArray arr;
    for (const QVariant &v : m_profiles) arr.push_back(QJsonObject::fromVariantMap(v.toMap()));
    QJsonObject root; root.insert(QStringLiteral("schemaVersion"), 1); root.insert(QStringLiteral("profiles"), arr);
    QSaveFile f(m_dataDir + QStringLiteral("/connections.json"));
    return f.open(QIODevice::WriteOnly) && f.write(QJsonDocument(root).toJson()) > 0 && f.commit();
}

QString ConnectionsManager::pickExecutable()
{
    return QFileDialog::getOpenFileName(nullptr, tr("Escolher jogo ou aplicação"), QString(),
                                        tr("Executáveis (*.exe)"));
}

QString ConnectionsManager::addProfile(const QString &name, const QString &exePath, const QString &group, const QString &targets)
{
    const QFileInfo fi(exePath);
    if (!fi.exists() || !fi.isFile() || fi.suffix().compare(QStringLiteral("exe"), Qt::CaseInsensitive) != 0 || !fi.isAbsolute()) {
        emit operationFinished(false, tr("Connections"), tr("Escolhe um ficheiro .exe existente."));
        return {};
    }
    QVariantMap p;
    const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    p.insert(QStringLiteral("id"), id);
    p.insert(QStringLiteral("name"), name.trimmed().isEmpty() ? fi.completeBaseName() : name.trimmed().left(60));
    p.insert(QStringLiteral("exe"), fi.absoluteFilePath());
    p.insert(QStringLiteral("group"), group.trimmed().left(40));
    p.insert(QStringLiteral("targets"), parseTargets(targets));
    m_profiles.push_back(p);
    if (!saveProfiles()) { m_profiles.removeLast(); emit operationFinished(false, tr("Connections"), tr("Não foi possível guardar o perfil.")); return {}; }
    emit profilesChanged();
    return id;
}

bool ConnectionsManager::updateProfile(const QString &id, const QString &name, const QString &group, const QString &targets)
{
    for (QVariant &v : m_profiles) {
        QVariantMap p = v.toMap();
        if (p.value(QStringLiteral("id")).toString() != id) continue;
        const QVariantMap backup = p;
        if (!name.trimmed().isEmpty()) p.insert(QStringLiteral("name"), name.trimmed().left(60));
        p.insert(QStringLiteral("group"), group.trimmed().left(40));
        p.insert(QStringLiteral("targets"), parseTargets(targets));
        v = p;
        if (!saveProfiles()) { v = backup; return false; }
        emit profilesChanged();
        return true;
    }
    return false;
}

bool ConnectionsManager::removeProfile(const QString &id)
{
    for (qsizetype i = 0; i < m_profiles.size(); ++i) {
        if (m_profiles[i].toMap().value(QStringLiteral("id")).toString() != id) continue;
        const QVariant backup = m_profiles[i];
        m_profiles.removeAt(i);
        if (!saveProfiles()) { m_profiles.insert(i, backup); return false; }
        emit profilesChanged();
        return true;
    }
    return false;
}

void ConnectionsManager::setBusy(bool b, const QString &status)
{
    m_busy = b;
    m_progress = b ? m_progress : 0;
    m_status = status;
    emit busyChanged();
}

void ConnectionsManager::analyze(const QString &target)
{
    if (m_busy) return;
    const QString t = target.trimmed();
    if (t.isEmpty()) { emit operationFinished(false, tr("Connections"), tr("Indica um hostname ou IP de teste.")); return; }
    *m_cancel = false;
    m_progress = 0;
    setBusy(true, tr("A analisar a rota…"));
    const QVariantList adapters = m_network ? m_network->adapters() : QVariantList();
    auto cancel = m_cancel;
    QObject *self = this;
    m_watcher.setFuture(QtConcurrent::run([t, adapters, cancel, self] { return runAnalysis(t, adapters, cancel, self); }));
}

void ConnectionsManager::cancel()
{
    *m_cancel = true;
    if (m_trace && m_trace->state() != QProcess::NotRunning) {
        m_trace->kill();
        m_traceOutput += tr("\n[cancelado]\n");
        emit traceChanged();
    }
}

void ConnectionsManager::runTrace(const QString &kind, const QString &ip)
{
    if (traceRunning()) return;
    // Só IPs literais válidos e argumentos fixos: nenhum texto livre chega ao processo.
    if (!vx::net::classifyIp(ip.toStdString())) { emit operationFinished(false, tr("Percurso"), tr("Analisa primeiro um destino para obter o IP.")); return; }
    const bool path = kind == QLatin1String("pathping");
    if (!path && kind != QLatin1String("tracert")) return;
#ifdef _WIN32
    const QString exe = qEnvironmentVariable("SystemRoot", QStringLiteral("C:\\Windows")) + QStringLiteral("\\System32\\") + (path ? QStringLiteral("PATHPING.EXE") : QStringLiteral("TRACERT.EXE"));
    QStringList args = path ? QStringList{QStringLiteral("-n"), QStringLiteral("-h"), QStringLiteral("20"), QStringLiteral("-q"), QStringLiteral("10"),
                                          QStringLiteral("-p"), QStringLiteral("250"), QStringLiteral("-w"), QStringLiteral("1000"), ip}
                            : QStringList{QStringLiteral("-d"), QStringLiteral("-h"), QStringLiteral("20"), QStringLiteral("-w"), QStringLiteral("1000"), ip};
    if (!m_trace) {
        m_trace = new QProcess(this);
        connect(m_trace, &QProcess::readyReadStandardOutput, this, [this] {
            m_traceOutput += QString::fromLocal8Bit(m_trace->readAllStandardOutput());
            if (m_traceOutput.size() > 60000) m_traceOutput = m_traceOutput.right(60000);
            emit traceChanged();
        });
        connect(m_trace, &QProcess::finished, this, [this] { m_traceTimeout.stop(); m_traceOutput += tr("\n[terminado]\n"); emit traceChanged(); });
        connect(m_trace, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
            if (e == QProcess::FailedToStart) { m_traceOutput += tr("\n[não foi possível iniciar a ferramenta do Windows]\n"); emit traceChanged(); }
        });
    }
    m_traceKind = kind;
    m_traceOutput = tr("A executar %1 para %2 (só quando pedido; pode demorar)…\n").arg(kind, ip);
    m_trace->start(exe, args);
    m_traceTimeout.start(path ? 240000 : 90000);
    emit traceChanged();
#else
    Q_UNUSED(path)
    emit operationFinished(false, tr("Percurso"), tr("tracert/pathping só estão disponíveis no Windows."));
#endif
}

QString ConnectionsManager::exportAnalysis(bool hideSensitive)
{
    if (m_analysis.isEmpty() || !m_analysis.value(QStringLiteral("ok")).toBool()) {
        emit operationFinished(false, tr("Exportar"), tr("Ainda não há uma análise para exportar."));
        return {};
    }
    QVariantMap a = m_analysis;
    if (hideSensitive) {
        for (const char *k : {"gateway", "sourceAddress", "resolvedIp", "target"}) {
            const QString v = a.value(QString::fromLatin1(k)).toString();
            if (vx::net::isPrivateV4(v.toStdString())) a.insert(QString::fromLatin1(k), QStringLiteral("(oculto)"));
        }
        a.insert(QStringLiteral("adapterName"), QStringLiteral("(oculto)"));
    }
    QDir dir(m_dataDir + QStringLiteral("/exports"));
    dir.mkpath(QStringLiteral("."));
    const QString path = dir.filePath(QStringLiteral("connections-%1.json").arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"))));
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(QJsonDocument(QJsonObject::fromVariantMap(a)).toJson()) <= 0 || !f.commit()) {
        emit operationFinished(false, tr("Exportar"), tr("Não foi possível gravar o ficheiro."));
        return {};
    }
    emit operationFinished(true, tr("Exportar"), tr("Análise guardada em %1").arg(QDir::toNativeSeparators(path)));
    return path;
}
