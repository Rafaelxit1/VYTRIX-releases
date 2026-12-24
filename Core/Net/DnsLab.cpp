#include "DnsLab.h"

#include <QDateTime>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtConcurrent>

#include <algorithm>

#include "DnsBenchmark.h"
#include "IpAddr.h"

namespace {

struct Row { QString providerId, label, note; bool v6 = false; };

QVariantMap benchmark(const QVariantList &providers, const QString &sourceV4, bool includeV6,
                      std::shared_ptr<std::atomic<bool>> cancelPtr, QObject *notify)
{
    std::vector<vx::net::Resolver> resolvers;
    std::vector<Row> rows;
    for (const QVariant &pv : providers) {
        const QVariantMap p = pv.toMap();
        const QString id = p.value(QStringLiteral("id")).toString();
        const QString name = p.value(QStringLiteral("name")).toString();
        const QString profile = p.value(QStringLiteral("profile")).toString();
        const QStringList v4 = p.value(QStringLiteral("ipv4")).toStringList();
        const QStringList v6 = p.value(QStringLiteral("ipv6")).toStringList();
        if (!v4.isEmpty() && vx::net::parseIPv4(v4.first().toStdString())) {
            resolvers.push_back({id.toStdString(), name.toStdString(), profile.toStdString(), v4.first().toStdString(), vx::net::IpFamily::V4});
            rows.push_back({id, name, profile, false});
        }
        if (includeV6 && !v6.isEmpty() && vx::net::parseIPv6(v6.first().toStdString())) {
            resolvers.push_back({id.toStdString() + "-v6", name.toStdString(), profile.toStdString(), v6.first().toStdString(), vx::net::IpFamily::V6});
            rows.push_back({id, name, profile, true});
        }
    }
    vx::net::BenchConfig cfg;
    cfg.includeAAAA = includeV6;
    // Encaminha cada consulta para a família certa (o IPv4 fica associado ao adaptador escolhido).
    class SourceBound : public vx::net::IDnsTransport {
    public:
        SourceBound(const std::string &s) : m_v4(s) {}
        bool exchange(const std::string &server, uint16_t port, const std::vector<uint8_t> &q, int t, std::vector<uint8_t> &r,
                      double &ms, std::string &e) override
        {
            const auto fam = vx::net::classifyIp(server);
            if (!fam) { e = "endereço inválido"; return false; }
            return (*fam == vx::net::IpFamily::V4 ? static_cast<vx::net::IDnsTransport &>(m_v4)
                                                  : static_cast<vx::net::IDnsTransport &>(m_v6)).exchange(server, port, q, t, r, ms, e);
        }
        vx::net::UdpDnsTransport m_v4;
        vx::net::UdpDnsTransport m_v6;
    } bound(sourceV4.toStdString());

    auto results = vx::net::runDnsBenchmark(resolvers, cfg, bound, *cancelPtr, [notify](double f, const std::string &what) {
        QMetaObject::invokeMethod(notify, "reportProgress", Qt::QueuedConnection, Q_ARG(double, f),
                                  Q_ARG(QString, QObject::tr("A medir %1…").arg(QString::fromStdString(what))));
    });

    QVariantMap out;
    if (*cancelPtr) { out.insert(QStringLiteral("ok"), false); out.insert(QStringLiteral("error"), QObject::tr("Benchmark cancelado.")); return out; }

    // O vencedor só conta entre os resolvers IPv4 (é o que o VYTRIX aplica).
    std::vector<vx::net::ResolverResult> v4only;
    std::vector<size_t> v4index;
    for (size_t i = 0; i < results.size(); ++i)
        if (!rows[i].v6) { v4only.push_back(results[i]); v4index.push_back(i); }
    const auto best = vx::net::pickBestResolver(v4only);
    const int reliable = static_cast<int>(std::count_if(v4only.begin(), v4only.end(), [](const auto &r) { return r.summary.hasRtt && r.successPct >= 90.0; }));

    QVariantList list;
    for (size_t i = 0; i < results.size(); ++i) {
        const auto &r = results[i];
        QVariantMap m;
        const bool isBest = best && !rows[i].v6 && v4index[*best] == i;
        m.insert(QStringLiteral("providerId"), rows[i].providerId);
        m.insert(QStringLiteral("label"), rows[i].label + (rows[i].v6 ? QStringLiteral(" (IPv6)") : QString()));
        m.insert(QStringLiteral("note"), rows[i].note);
        m.insert(QStringLiteral("server"), QString::fromStdString(r.resolver.server));
        m.insert(QStringLiteral("family"), rows[i].v6 ? QStringLiteral("IPv6") : QStringLiteral("IPv4"));
        m.insert(QStringLiteral("hasRtt"), r.summary.hasRtt);
        m.insert(QStringLiteral("medianMs"), r.summary.hasRtt ? r.summary.medianMs : -1.0);
        m.insert(QStringLiteral("p95Ms"), r.summary.hasRtt ? r.summary.p95Ms : -1.0);
        m.insert(QStringLiteral("successPct"), r.successPct);
        m.insert(QStringLiteral("answers"), r.answers);
        m.insert(QStringLiteral("timeouts"), r.timeouts);
        m.insert(QStringLiteral("errors"), r.serverErrors + r.malformed + r.sendErrors + r.nxdomain);
        m.insert(QStringLiteral("measured"), static_cast<int>(r.samples.size()));
        m.insert(QStringLiteral("best"), isBest);
        QString state;
        if (!r.summary.hasRtt) state = rows[i].v6 ? QObject::tr("IPv6 indisponível") : QObject::tr("Sem resposta");
        else if (r.successPct < 90.0) state = QObject::tr("Instável");
        else if (isBest) state = QObject::tr("Melhor medido");
        else state = QObject::tr("OK");
        m.insert(QStringLiteral("state"), state);
        list.push_back(m);
    }
    QString verdict;
    if (best) verdict = QObject::tr("Diferença consistente: %1 foi o mais rápido nesta medição.").arg(QString::fromStdString(v4only[*best].resolver.label));
    else if (reliable >= 2) verdict = QObject::tr("Resultados semelhantes: a diferença não é consistente nem útil. Escolhe pelo que preferires (privacidade, filtragem).");
    else verdict = QObject::tr("Não há resultados fiáveis suficientes para comparar.");
    out.insert(QStringLiteral("ok"), true);
    out.insert(QStringLiteral("results"), list);
    out.insert(QStringLiteral("best"), best ? QString::fromStdString(v4only[*best].resolver.id) : QString());
    out.insert(QStringLiteral("verdict"), verdict);
    return out;
}

} // namespace

DnsLab::DnsLab(QObject *parent) : QObject(parent)
{
    QFile f(QStringLiteral(":/Catalog/dns_providers.json"));
    if (f.open(QIODevice::ReadOnly)) {
        const QJsonObject root = QJsonDocument::fromJson(f.readAll()).object();
        m_catalogVersion = QStringLiteral("v%1 · %2").arg(root.value(QStringLiteral("version")).toInt()).arg(root.value(QStringLiteral("updated")).toString());
        for (const QJsonValue &v : root.value(QStringLiteral("providers")).toArray()) m_providers.push_back(v.toObject().toVariantMap());
    }
    connect(&m_watcher, &QFutureWatcher<QVariantMap>::finished, this, [this] {
        const QVariantMap r = m_watcher.result();
        m_busy = false; m_progress = 0; m_status.clear();
        emit busyChanged();
        if (!r.value(QStringLiteral("ok")).toBool()) {
            emit operationFinished(false, tr("Benchmark DNS"), r.value(QStringLiteral("error")).toString());
            return;
        }
        m_results = r.value(QStringLiteral("results")).toList();
        m_best = r.value(QStringLiteral("best")).toString();
        m_verdict = r.value(QStringLiteral("verdict")).toString();
        m_measuredAt = QDateTime::currentDateTime().toString(QStringLiteral("dd/MM/yyyy HH:mm:ss"));
        emit resultsChanged();
        emit operationFinished(true, tr("Benchmark DNS"), m_verdict);
    });
}

DnsLab::~DnsLab()
{
    *m_cancel = true;
    m_watcher.waitForFinished();
}

void DnsLab::reportProgress(double fraction, const QString &what)
{
    m_progress = fraction; m_status = what;
    emit busyChanged();
}

void DnsLab::run(const QString &sourceIPv4, bool includeIPv6)
{
    if (m_busy) return;
    const QString src = sourceIPv4.trimmed();
    if (!src.isEmpty() && !vx::net::parseIPv4(src.toStdString())) {
        emit operationFinished(false, tr("Benchmark DNS"), tr("O IP de origem do adaptador não é válido."));
        return;
    }
    if (m_providers.isEmpty()) {
        emit operationFinished(false, tr("Benchmark DNS"), tr("O catálogo de fornecedores DNS não foi carregado."));
        return;
    }
    *m_cancel = false;
    m_busy = true; m_progress = 0; m_status = tr("A preparar…");
    m_measuredVia = src.isEmpty() ? tr("rota por defeito do Windows") : tr("adaptador com o IP %1").arg(src);
    emit busyChanged();
    const QVariantList providers = m_providers;
    auto cancel = m_cancel;
    QObject *self = this;
    m_watcher.setFuture(QtConcurrent::run([providers, src, includeIPv6, cancel, self] { return benchmark(providers, src, includeIPv6, cancel, self); }));
}

void DnsLab::cancel() { *m_cancel = true; }
