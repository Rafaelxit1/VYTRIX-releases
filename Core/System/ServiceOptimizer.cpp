#include "ServiceOptimizer.h"

#include "ServiceClient.h"
#include "SystemOperations.h"

#include "Service/ServiceClassifier.h"

#include <QHash>
#include <QMetaObject>
#include <QSet>
#include <QtConcurrent>

#include <algorithm>

#ifdef _WIN32
#include "Service/ServiceInspector.h"
#endif

using namespace vytrix::service;

namespace {

QString startLabel(std::uint32_t type)
{
    switch (type) {
    case kScStartBoot: return QStringLiteral("Arranque do sistema");
    case kScStartSystem: return QStringLiteral("Arranque do sistema operativo");
    case kScStartAuto: return QStringLiteral("Automático");
    case kScStartDemand: return QStringLiteral("Manual");
    case kScStartDisabled: return QStringLiteral("Desativado");
    default: return QStringLiteral("Desconhecido");
    }
}

QString categoryCode(Category c)
{
    switch (c) {
    case Category::Critical: return QStringLiteral("critical");
    case Category::KeepEnabled: return QStringLiteral("keep");
    case Category::Optional: return QStringLiteral("optional");
    case Category::SafeToDisable: return QStringLiteral("safe");
    }
    return QStringLiteral("optional");
}

QString categoryLabel(Category c)
{
    switch (c) {
    case Category::Critical: return QStringLiteral("Crítico");
    case Category::KeepEnabled: return QStringLiteral("Manter ativo");
    case Category::Optional: return QStringLiteral("Opcional");
    case Category::SafeToDisable: return QStringLiteral("Seguro de desativar");
    }
    return QStringLiteral("Opcional");
}

int categoryRank(const QString &code, const QString &tier)
{
    if (code == QLatin1String("safe")) return tier == QLatin1String("conservative") ? 0 : 1;
    if (code == QLatin1String("optional")) return 2;
    if (code == QLatin1String("keep")) return 3;
    return 4;
}

#ifdef _WIN32
QVariantMap analyzeNow()
{
    namespace scm = vytrix::service::scm;
    QVariantMap out;
    std::vector<std::wstring> names;
    const DWORD error = scm::enumerateNames(names);
    if (error != ERROR_SUCCESS) {
        out.insert(QStringLiteral("error"), QStringLiteral("Não foi possível enumerar os serviços (erro Windows %1).").arg(error));
        return out;
    }
    const MachineContext ctx = scm::collectContext();

    QVariantList entries;
    entries.reserve(static_cast<qsizetype>(names.size()));
    for (const std::wstring &name : names) {
        ServiceFacts facts;
        scm::inspect(name, facts); // em falha, infoComplete=false → "Manter ativo" (incerteza)
        const Classification c = classify(facts, ctx);

        int activeDependents = 0;
        for (const auto &dep : facts.dependents)
            if (dep.startType != kScStartDisabled) ++activeDependents;

        QVariantMap item;
        item.insert(QStringLiteral("name"), QString::fromStdWString(name));
        const QString display = QString::fromUtf8(facts.displayName.c_str());
        item.insert(QStringLiteral("display"), display.isEmpty() ? QString::fromStdWString(name) : display);
        item.insert(QStringLiteral("description"), QString::fromUtf8(facts.description.c_str()));
        item.insert(QStringLiteral("category"), categoryCode(c.category));
        item.insert(QStringLiteral("categoryLabel"), categoryLabel(c.category));
        const QString tier = c.category == Category::SafeToDisable
            ? (c.tier == Tier::Conservative ? QStringLiteral("conservative") : QStringLiteral("extended")) : QString();
        item.insert(QStringLiteral("tier"), tier);
        item.insert(QStringLiteral("tierLabel"), tier == QLatin1String("conservative") ? QStringLiteral("Conservador")
                                                 : tier == QLatin1String("extended") ? QStringLiteral("Só abrangente") : QString());
        item.insert(QStringLiteral("startLabel"), startLabel(facts.startType));
        item.insert(QStringLiteral("running"), facts.state == kScStateRunning);
        item.insert(QStringLiteral("triggers"), static_cast<int>(facts.triggerCount));
        item.insert(QStringLiteral("activeDependents"), activeDependents);
        item.insert(QStringLiteral("thirdParty"), !facts.microsoftBinary);
        item.insert(QStringLiteral("alreadyDisabled"), c.alreadyDisabled);
        QStringList reasons;
        for (const std::string &r : c.reasons) reasons << QString::fromUtf8(r.c_str());
        item.insert(QStringLiteral("reasons"), reasons.join(QLatin1Char(' ')));
        item.insert(QStringLiteral("consequence"), QString::fromUtf8(c.consequence.c_str()));
        item.insert(QStringLiteral("eligibleComprehensive"), eligibleForMode(DisableMode::Comprehensive, c));
        item.insert(QStringLiteral("eligibleConservative"), eligibleForMode(DisableMode::Conservative, c));
        item.insert(QStringLiteral("willStop"), c.stopAllowed && facts.state == kScStateRunning);
        entries.push_back(item);
    }
    std::sort(entries.begin(), entries.end(), [](const QVariant &a, const QVariant &b) {
        const QVariantMap x = a.toMap(), y = b.toMap();
        const int rx = categoryRank(x.value(QStringLiteral("category")).toString(), x.value(QStringLiteral("tier")).toString());
        const int ry = categoryRank(y.value(QStringLiteral("category")).toString(), y.value(QStringLiteral("tier")).toString());
        if (rx != ry) return rx < ry;
        return x.value(QStringLiteral("display")).toString().compare(y.value(QStringLiteral("display")).toString(), Qt::CaseInsensitive) < 0;
    });

    QStringList detected;
    if (ctx.isPortable) detected << QStringLiteral("computador portátil");
    if (ctx.isDomainJoined) detected << QStringLiteral("domínio");
    if (ctx.hasBluetoothRadio) detected << QStringLiteral("Bluetooth");
    if (ctx.hasImagingDevice) detected << QStringLiteral("câmara ou scanner");
    if (ctx.hasBiometricDevice) detected << QStringLiteral("biometria");
    if (ctx.hasSmartCardReader) detected << QStringLiteral("leitor de cartões");
    if (ctx.hasSensors) detected << QStringLiteral("sensores");
    if (ctx.hasModem) detected << QStringLiteral("modem");
    out.insert(QStringLiteral("entries"), entries);
    out.insert(QStringLiteral("detected"), detected);
    out.insert(QStringLiteral("contextComplete"), ctx.complete);
    return out;
}
#endif

} // namespace

ServiceOptimizer::ServiceOptimizer(ServiceClient *client, SystemOperations *operations, QObject *parent)
    : QObject(parent), m_client(client), m_operations(operations)
{
    connect(&m_analysisWatcher, &QFutureWatcher<QVariantMap>::finished, this, &ServiceOptimizer::finishAnalysis);
    if (m_client) connect(m_client, &ServiceClient::statusChanged, this, &ServiceOptimizer::busyChanged);
}

bool ServiceOptimizer::canApply() const
{
    return m_client && m_client->connected() && m_ready && !busy();
}

void ServiceOptimizer::setBusy(bool analyzing, bool applying)
{
    m_analyzing = analyzing;
    m_applying = applying;
    emit busyChanged();
}

void ServiceOptimizer::analyze()
{
    if (busy()) return;
#ifdef _WIN32
    m_error.clear();
    setBusy(true, false);
    m_analysisWatcher.setFuture(QtConcurrent::run(&analyzeNow));
#else
    m_error = QStringLiteral("A análise de serviços só está disponível no Windows.");
    emit analysisChanged();
#endif
}

void ServiceOptimizer::finishAnalysis()
{
    const QVariantMap result = m_analysisWatcher.result();
    m_error = result.value(QStringLiteral("error")).toString();
    m_ready = m_error.isEmpty();
    m_entries = result.value(QStringLiteral("entries")).toList();

    int critical = 0, keep = 0, optional = 0, safe = 0, disabled = 0, comprehensive = 0, conservative = 0;
    for (const QVariant &v : std::as_const(m_entries)) {
        const QVariantMap e = v.toMap();
        const QString c = e.value(QStringLiteral("category")).toString();
        if (c == QLatin1String("critical")) ++critical;
        else if (c == QLatin1String("keep")) ++keep;
        else if (c == QLatin1String("optional")) ++optional;
        else ++safe;
        if (e.value(QStringLiteral("alreadyDisabled")).toBool()) ++disabled;
        if (e.value(QStringLiteral("eligibleComprehensive")).toBool()) ++comprehensive;
        if (e.value(QStringLiteral("eligibleConservative")).toBool()) ++conservative;
    }
    m_summary = {
        {QStringLiteral("total"), static_cast<int>(m_entries.size())},
        {QStringLiteral("critical"), critical}, {QStringLiteral("keep"), keep},
        {QStringLiteral("optional"), optional}, {QStringLiteral("safe"), safe},
        {QStringLiteral("alreadyDisabled"), disabled},
        {QStringLiteral("eligibleComprehensive"), comprehensive},
        {QStringLiteral("eligibleConservative"), conservative},
        {QStringLiteral("detected"), result.value(QStringLiteral("detected")).toStringList().join(QStringLiteral(", "))},
        {QStringLiteral("contextComplete"), result.value(QStringLiteral("contextComplete"), true).toBool()}
    };
    setBusy(false, false);
    emit analysisChanged();
}

QVariantMap ServiceOptimizer::preview(const QString &mode) const
{
    const bool comprehensive = mode == QLatin1String("comprehensive");
    const QString key = comprehensive ? QStringLiteral("eligibleComprehensive") : QStringLiteral("eligibleConservative");
    QVariantList items;
    QStringList consequences;
    int protectedCount = 0, optional = 0, preservedSafe = 0, disabled = 0, willStop = 0;
    for (const QVariant &v : std::as_const(m_entries)) {
        const QVariantMap e = v.toMap();
        const QString c = e.value(QStringLiteral("category")).toString();
        if (e.value(key).toBool()) {
            QVariantMap item;
            item.insert(QStringLiteral("name"), e.value(QStringLiteral("name")));
            item.insert(QStringLiteral("display"), e.value(QStringLiteral("display")));
            item.insert(QStringLiteral("consequence"), e.value(QStringLiteral("consequence")));
            items.push_back(item);
            const QString cons = e.value(QStringLiteral("consequence")).toString();
            if (!cons.isEmpty() && !consequences.contains(cons)) consequences << cons;
            if (e.value(QStringLiteral("willStop")).toBool()) ++willStop;
        } else if (c == QLatin1String("critical") || c == QLatin1String("keep")) {
            ++protectedCount;
        } else if (c == QLatin1String("optional")) {
            ++optional;
        } else if (e.value(QStringLiteral("alreadyDisabled")).toBool()) {
            ++disabled;
        } else {
            ++preservedSafe; // seguro, mas só entra no modo abrangente
        }
    }
    QVariantMap out;
    out.insert(QStringLiteral("mode"), comprehensive ? QStringLiteral("comprehensive") : QStringLiteral("conservative"));
    out.insert(QStringLiteral("willChange"), static_cast<int>(items.size()));
    out.insert(QStringLiteral("willStopNow"), willStop);
    out.insert(QStringLiteral("protectedCount"), protectedCount);
    out.insert(QStringLiteral("optionalCount"), optional);
    out.insert(QStringLiteral("preservedCount"), preservedSafe);
    out.insert(QStringLiteral("alreadyDisabled"), disabled);
    out.insert(QStringLiteral("items"), items);
    out.insert(QStringLiteral("consequences"), consequences);
    return out;
}

void ServiceOptimizer::apply(const QString &mode)
{
    if (!canApply()) {
        emit operationFinished(false, QStringLiteral("Serviços"),
            QStringLiteral("Instala o Serviço VYTRIX e faz a análise antes de aplicar."));
        return;
    }
    const bool comprehensive = mode == QLatin1String("comprehensive");
    const QString key = comprehensive ? QStringLiteral("eligibleComprehensive") : QStringLiteral("eligibleConservative");
    QStringList names;
    QHash<QString, QString> display;
    for (const QVariant &v : std::as_const(m_entries)) {
        const QVariantMap e = v.toMap();
        if (!e.value(key).toBool()) continue;
        names << e.value(QStringLiteral("name")).toString();
        display.insert(e.value(QStringLiteral("name")).toString(), e.value(QStringLiteral("display")).toString());
    }
    if (names.isEmpty()) {
        emit operationFinished(true, QStringLiteral("Serviços"), QStringLiteral("Não há serviços elegíveis neste modo."));
        return;
    }
    m_done = 0;
    m_total = static_cast<int>(names.size());
    m_results.clear();
    m_resultSummary.clear();
    m_revertRun = false;
    m_runTitle = comprehensive ? QStringLiteral("Desativar serviços desnecessários")
                               : QStringLiteral("Desativar serviços selecionados");
    emit progressChanged();
    emit resultsChanged();
    setBusy(false, true);

    ServiceClient *client = m_client;
    auto *self = this;
    disconnect(&m_applyWatcher, nullptr, this, nullptr);
    connect(&m_applyWatcher, &QFutureWatcher<QVariantList>::finished, this, [this] {
        finishApply(m_applyWatcher.result(), m_runTitle, false);
    });
    m_applyWatcher.setFuture(QtConcurrent::run([client, self, names, display, comprehensive] {
        QVariantList results;
        for (const QString &name : names) {
            QVariantMap r = client->disableService(name, comprehensive);
            r.insert(QStringLiteral("name"), name);
            r.insert(QStringLiteral("display"), display.value(name, name));
            results.push_back(r);
            QMetaObject::invokeMethod(self, [self] { ++self->m_done; emit self->progressChanged(); }, Qt::QueuedConnection);
        }
        return results;
    }));
}

void ServiceOptimizer::revertAll()
{
    if (busy() || !m_client) return;
    if (!m_client->connected()) {
        emit operationFinished(false, QStringLiteral("Reverter serviços"),
            QStringLiteral("O Serviço VYTRIX não está disponível. Inicia-o para repor os serviços alterados."));
        return;
    }
    m_done = 0;
    m_total = 0;
    m_results.clear();
    m_resultSummary.clear();
    m_revertRun = true;
    m_runTitle = QStringLiteral("Reverter serviços");
    emit progressChanged();
    emit resultsChanged();
    setBusy(false, true);

    ServiceClient *client = m_client;
    auto *self = this;
    disconnect(&m_applyWatcher, nullptr, this, nullptr);
    connect(&m_applyWatcher, &QFutureWatcher<QVariantList>::finished, this, [this] {
        finishApply(m_applyWatcher.result(), m_runTitle, true);
    });
    m_applyWatcher.setFuture(QtConcurrent::run([client, self] {
        QVariantList results;
        const QStringList names = client->changedServiceNames();
        QMetaObject::invokeMethod(self, [self, total = static_cast<int>(names.size())] {
            self->m_total = total; emit self->progressChanged(); }, Qt::QueuedConnection);
        for (const QString &name : names) {
            QVariantMap r = client->restoreServiceByName(name); // só serviços; falhas individuais
            r.insert(QStringLiteral("name"), name);
            r.insert(QStringLiteral("display"), name);
            results.push_back(r);
            QMetaObject::invokeMethod(self, [self] { ++self->m_done; emit self->progressChanged(); }, Qt::QueuedConnection);
        }
        // Varrimento final: qualquer registo que não tenha sido listado (p. ex. nome muito longo).
        const QVariantMap sweep = client->restoreAllServices();
        if (sweep.value(QStringLiteral("failed")).toInt() > 0) {
            QVariantMap r = sweep;
            r.insert(QStringLiteral("name"), QStringLiteral("(outros registos)"));
            r.insert(QStringLiteral("display"), QStringLiteral("Outros registos do ledger"));
            r.insert(QStringLiteral("ok"), false);
            results.push_back(r);
        }
        return results;
    }));
}

void ServiceOptimizer::finishApply(const QVariantList &results, const QString &title, bool revert)
{
    QVariantList rows = results;
    int changed = 0, skipped = 0, failed = 0, stopped = 0, nextStart = 0;
    for (const QVariant &v : std::as_const(rows)) {
        const QVariantMap r = v.toMap();
        if (!r.value(QStringLiteral("ok")).toBool()) { ++failed; continue; }
        if (r.value(QStringLiteral("skipped")).toBool()) { ++skipped; continue; }
        ++changed;
        if (r.value(QStringLiteral("stoppedNow")).toBool()) ++stopped;
        else if (!revert) ++nextStart;
    }

    // Reversão: acrescenta os snapshots locais de versões anteriores (só serviços).
    QString legacyNote;
    if (revert && m_operations) {
        const QVariantMap legacy = m_operations->restoreLegacyServiceSnapshots();
        const int legacyRestored = legacy.value(QStringLiteral("restored")).toInt();
        const int legacyFailed = legacy.value(QStringLiteral("failed")).toInt();
        changed += legacyRestored;
        failed += legacyFailed;
        if (legacyRestored + legacyFailed > 0)
            legacyNote = QStringLiteral(" Snapshots antigos: %1 repostos, %2 com falha.").arg(legacyRestored).arg(legacyFailed);
        if (legacyFailed > 0) {
            QVariantMap r;
            r.insert(QStringLiteral("name"), QStringLiteral("(snapshots antigos)"));
            r.insert(QStringLiteral("display"), QStringLiteral("Snapshots de versões anteriores"));
            r.insert(QStringLiteral("ok"), false);
            r.insert(QStringLiteral("message"), legacy.value(QStringLiteral("message")).toString());
            rows.push_back(r);
        }
    }

    m_results = rows;
    m_resultSummary = {
        {QStringLiteral("changed"), changed}, {QStringLiteral("skipped"), skipped},
        {QStringLiteral("failed"), failed}, {QStringLiteral("stoppedNow"), stopped},
        {QStringLiteral("nextStart"), nextStart}, {QStringLiteral("revert"), revert}
    };
    setBusy(false, false);
    emit resultsChanged();
    if (m_client) m_client->refresh();

    QString message;
    if (revert) {
        message = changed == 0 && failed == 0
            ? QStringLiteral("Não havia serviços alterados pelo VYTRIX para repor.")
            : QStringLiteral("%1 serviços repostos, %2 com falha.").arg(changed).arg(failed);
    } else {
        message = QStringLiteral("%1 alterados (%2 parados agora, %3 só no próximo arranque do serviço), %4 já estavam desativados, %5 recusados ou com falha.")
                      .arg(changed).arg(stopped).arg(nextStart).arg(skipped).arg(failed);
    }
    emit operationFinished(failed == 0, title, message + legacyNote);
    analyze(); // atualiza a lista com o estado novo
}
