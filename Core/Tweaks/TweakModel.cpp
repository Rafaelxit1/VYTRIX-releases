#include "TweakModel.h"

#include <QDateTime>
#include <QVariantMap>

#include "AppSettings.h"
#include "NotificationCenter.h"
#include "System/Elevation.h"

using namespace vx;

namespace {

QString q(const std::string &s) { return QString::fromStdString(s); }

QString riskName(Risk r)
{
    switch (r) {
    case Risk::Safe: return QStringLiteral("safe");
    case Risk::Medium: return QStringLiteral("medium");
    case Risk::Expert: return QStringLiteral("expert");
    }
    return QStringLiteral("safe");
}

QString fmtValue(const std::optional<RegValue> &v)
{
    if (!v) return QStringLiteral("(não existe)");
    if (v->type == RegType::String) return QStringLiteral("\"%1\"").arg(q(v->text));
    return QString::number(v->number);
}

QString fmtKey(const RegKey &k)
{
    const QString root = k.hive == Hive::HKLM ? QStringLiteral("HKLM")
                       : k.hive == Hive::NvDrs ? QStringLiteral("Perfil NVIDIA")
                       : QStringLiteral("HKCU");
    return QStringLiteral("%1\\%2\\%3").arg(root, q(k.path), q(k.name));
}

QString actionText(const std::string &a)
{
    if (a == "apply") return QStringLiteral("Ativado");
    if (a == "revert") return QStringLiteral("Revertido");
    if (a == "drift-fix") return QStringLiteral("Reaplicado");
    return q(a);
}

} // namespace

TweakModel::TweakModel(TweakEngine &engine, IRegistry &reg, IStateStore &store,
                       NotificationCenter *notifications, AppSettings *settings,
                       const HwProfile &hw, QObject *parent)
    : QAbstractListModel(parent), m_engine(engine), m_reg(reg), m_store(store),
      m_notifications(notifications), m_settings(settings), m_hw(hw)
{
    for (const auto &d : m_engine.catalog()) {
        const QString c = q(d.category);
        if (!m_categories.contains(c)) m_categories << c;
    }
    refresh();
}

int TweakModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(m_engine.catalog().size());
}

QHash<int, QByteArray> TweakModel::roleNames() const
{
    return {
        {IdRole, "tweakId"},       {TitleRole, "title"},       {DescriptionRole, "description"},
        {NoteRole, "note"},        {CategoryRole, "category"}, {RiskRole, "risk"},
        {StateRole, "tweakState"}, {RebootRole, "reboot"},     {NeedsAdminRole, "needsAdmin"},
        {ErrorRole, "lastError"},  {EvidenceRole, "evidence"}, {ImpactsRole, "impacts"},
        {ApplicableRole, "applicable"}, {WhyNotRole, "whyNot"},
    };
}

QVariant TweakModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= rowCount())
        return {};
    const TweakDef &d = m_engine.catalog()[static_cast<size_t>(index.row())];
    switch (role) {
    case IdRole: return q(d.id);
    case TitleRole: return q(d.title);
    case DescriptionRole: return q(d.description);
    case NoteRole: return q(d.note);
    case CategoryRole: return q(d.category);
    case RiskRole: return riskName(d.risk);
    case StateRole: {
        const TweakState s = m_states[static_cast<size_t>(index.row())];
        return s == TweakState::Active ? QStringLiteral("on")
             : s == TweakState::Drifted ? QStringLiteral("drift") : QStringLiteral("off");
    }
    case RebootRole: return d.reboot;
    case NeedsAdminRole: return d.needsAdmin();
    case ErrorRole: return m_errors.value(q(d.id));
    case EvidenceRole: return QString(QChar::fromLatin1(d.evidence));
    case ImpactsRole: {
        QStringList l;
        for (const auto &i : d.impacts) l << q(i);
        return l;
    }
    case ApplicableRole: return vx::applies(d, m_hw);
    case WhyNotRole: {
        std::string why;
        vx::applies(d, m_hw, &why);
        return q(why);
    }
    }
    return {};
}

int TweakModel::activeCount() const
{
    int n = 0;
    for (TweakState s : m_states)
        if (s != TweakState::Inactive) ++n;
    return n;
}

int TweakModel::driftCount() const
{
    int n = 0;
    for (TweakState s : m_states)
        if (s == TweakState::Drifted) ++n;
    return n;
}

bool TweakModel::isAdmin() const { return Elevation::isAdmin(); }

int TweakModel::rowOf(const QString &id) const
{
    const auto &cat = m_engine.catalog();
    const std::string sid = id.toStdString();
    for (size_t i = 0; i < cat.size(); ++i)
        if (cat[i].id == sid) return static_cast<int>(i);
    return -1;
}

void TweakModel::refresh()
{
    beginResetModel();
    m_states.clear();
    for (const auto &d : m_engine.catalog())
        m_states.push_back(m_engine.state(d.id));
    endResetModel();
    emit changed();
}

void TweakModel::rowChanged(int row)
{
    m_states[static_cast<size_t>(row)] = m_engine.state(m_engine.catalog()[static_cast<size_t>(row)].id);
    const QModelIndex idx = index(row);
    emit dataChanged(idx, idx);
    emit changed();
}

void TweakModel::notify(const QString &type, const QString &title, const QString &body)
{
    if (m_notifications) m_notifications->post(type, title, body);
}

bool TweakModel::blockedByAdmin(int row)
{
    const TweakDef &d = m_engine.catalog()[static_cast<size_t>(row)];
    if (!d.needsAdmin() || Elevation::isAdmin()) return false;
    const QString msg = QStringLiteral("Este tweak altera o sistema e precisa de administrador. "
                                       "Usa \"Reiniciar como administrador\".");
    m_errors[q(d.id)] = msg;
    notify(QStringLiteral("warning"), q(d.title), msg);
    rowChanged(row);
    emit adminRequired();
    return true;
}

bool TweakModel::toggleId(const QString &id, bool enable)
{
    const int row = rowOf(id);
    if (row < 0) return false;
    const TweakDef &d = m_engine.catalog()[static_cast<size_t>(row)];

    const TweakState before = m_engine.state(d.id);
    if (enable && before == TweakState::Active) return true;
    if (!enable && before == TweakState::Inactive) return true;

    if (enable) {
        std::string why;
        if (!vx::applies(d, m_hw, &why)) {
            m_errors[id] = q(why);
            notify(QStringLiteral("warning"), q(d.title), q(why));
            rowChanged(row);
            return false;
        }
        if (d.risk == Risk::Expert && m_settings && m_settings->safeMode()) {
            const QString msg = QStringLiteral("O Modo seguro está ligado. Desliga-o em Settings > Segurança para usar opções Expert.");
            m_errors[id] = msg;
            notify(QStringLiteral("warning"), q(d.title), msg);
            rowChanged(row);
            return false;
        }
    }
    if (blockedByAdmin(row)) return false;

    const Result r = enable ? m_engine.apply(d.id) : m_engine.revert(d.id);
    rowChanged(row);
    if (r.ok) {
        m_errors.remove(id);
        QString body = enable ? QStringLiteral("Ativado e verificado no Windows.")
                              : QStringLiteral("Revertido: valores originais repostos e verificados.");
        if (r.needsReboot) body += QStringLiteral(" Reinicia o PC (ou termina a sessão) para fazer efeito.");
        notify(QStringLiteral("success"), q(d.title), body);
    } else {
        m_errors[id] = q(r.error);
        notify(QStringLiteral("error"), q(d.title), q(r.error));
        rowChanged(row);
    }
    const TweakState after = m_engine.state(d.id);
    return enable ? after == TweakState::Active : after == TweakState::Inactive;
}

bool TweakModel::isActiveId(const QString &id) const
{
    const int row = rowOf(id);
    if (row < 0) return false;
    return m_engine.state(m_engine.catalog()[static_cast<size_t>(row)].id) != TweakState::Inactive;
}

bool TweakModel::isApplicableId(const QString &id) const
{
    const int row = rowOf(id);
    return row >= 0 && vx::applies(m_engine.catalog()[static_cast<size_t>(row)], m_hw);
}

bool TweakModel::needsAdminId(const QString &id) const
{
    const int row = rowOf(id);
    return row >= 0 && m_engine.catalog()[static_cast<size_t>(row)].needsAdmin();
}

QString TweakModel::stateId(const QString &id) const
{
    const int row = rowOf(id);
    if (row < 0) return QStringLiteral("desconhecido");
    switch (m_engine.state(m_engine.catalog()[static_cast<size_t>(row)].id)) {
    case TweakState::Active: return QStringLiteral("activo");
    case TweakState::Drifted: return QStringLiteral("alterado externamente");
    case TweakState::Inactive: return QStringLiteral("inactivo");
    }
    return QStringLiteral("desconhecido");
}

QString TweakModel::titleId(const QString &id) const
{
    const int row = rowOf(id);
    return row >= 0 ? q(m_engine.catalog()[static_cast<size_t>(row)].title) : id;
}

void TweakModel::fixDriftId(const QString &id)
{
    const int row = rowOf(id);
    if (row < 0) return;
    if (blockedByAdmin(row)) return;
    const TweakDef &d = m_engine.catalog()[static_cast<size_t>(row)];
    const Result r = m_engine.apply(d.id);  // já há snapshot: só repõe os valores do tweak
    if (r.ok) {
        m_errors.remove(id);
        notify(QStringLiteral("success"), q(d.title), QStringLiteral("Valores do tweak repostos."));
    } else {
        m_errors[id] = q(r.error);
        notify(QStringLiteral("error"), q(d.title), q(r.error));
    }
    rowChanged(row);
}

QString TweakModel::detailsId(const QString &id)
{
    const int row = rowOf(id);
    if (row < 0) return {};
    const TweakDef &d = m_engine.catalog()[static_cast<size_t>(row)];

    Snapshot snap;
    const bool hasSnap = m_store.loadSnapshot(d.id, snap);

    QStringList lines;
    for (size_t i = 0; i < d.ops.size(); ++i) {
        const RegOp &op = d.ops[i];
        std::optional<RegValue> before;
        if (hasSnap && i < snap.entries.size()) {
            if (snap.entries[i].existed) before = snap.entries[i].value;
        } else {
            std::string err;
            m_reg.read(op.key, before, err);
        }
        lines << QStringLiteral("%1\n    %2: %3   →   %4")
                     .arg(fmtKey(op.key),
                          hasSnap ? QStringLiteral("original") : QStringLiteral("agora"),
                          fmtValue(before), fmtValue(op.target));
    }
    if (!d.sources.empty()) {
        QStringList src;
        for (const auto &s : d.sources) src << q(s);
        lines << QStringLiteral("\nFontes: ") + src.join(QStringLiteral("  ·  "));
    }
    return lines.join(QStringLiteral("\n"));
}

bool TweakModel::restoreAllManagedChanges(QString *error)
{
    if (!Elevation::isAdmin()) {
        bool needsAdmin = false;
        for (const auto &d : m_engine.catalog())
            if (d.needsAdmin() && m_engine.state(d.id) != TweakState::Inactive) needsAdmin = true;
        if (needsAdmin) {
            emit adminRequired();
            if (error) *error = QStringLiteral("Existem optimizações que exigem permissões de administrador.");
            return false;
        }
    }
    const RevertAllResult r = m_engine.revertAll();
    refresh();
    if (r.failed == 0) return true;
    if (error) *error = QStringLiteral("%1 tweak(s) revertido(s), %2 falharam: %3")
        .arg(r.restored).arg(r.failed).arg(q(r.errors.empty() ? std::string() : r.errors.front()));
    return false;
}

void TweakModel::revertAll()
{
    QString error;
    if (restoreAllManagedChanges(&error))
        notify(QStringLiteral("success"), QStringLiteral("Restauro completo"),
               QStringLiteral("Todos os tweaks foram repostos para os valores originais."));
    else
        notify(QStringLiteral("warning"), QStringLiteral("Restauro parcial"), error);
}

QVariantList TweakModel::history()
{
    QVariantList out;
    for (const HistoryEntry &h : m_store.history(60)) {
        const TweakDef *d = m_engine.find(h.tweakId);
        QVariantMap m;
        m[QStringLiteral("when")] = QDateTime::fromSecsSinceEpoch(h.timestamp).toString(QStringLiteral("dd/MM HH:mm"));
        m[QStringLiteral("title")] = d ? q(d->title) : q(h.tweakId);
        m[QStringLiteral("action")] = actionText(h.action);
        m[QStringLiteral("ok")] = h.ok;
        m[QStringLiteral("detail")] = q(h.detail);
        out << m;
    }
    return out;
}

// ---------------------------------------------------------------------------

TweakFilterModel::TweakFilterModel(QObject *parent) : QSortFilterProxyModel(parent)
{
    connect(this, &QAbstractItemModel::rowsInserted, this, &TweakFilterModel::countChanged);
    connect(this, &QAbstractItemModel::rowsRemoved, this, &TweakFilterModel::countChanged);
    connect(this, &QAbstractItemModel::modelReset, this, &TweakFilterModel::countChanged);
    connect(this, &QAbstractItemModel::layoutChanged, this, &TweakFilterModel::countChanged);
}

void TweakFilterModel::setCategory(const QString &c)
{
    if (m_category == c) return;
    m_category = c;
    invalidateFilter();
    emit filterChanged();
    emit countChanged();
}

void TweakFilterModel::setOnlyActive(bool v)
{
    if (m_onlyActive == v) return;
    m_onlyActive = v;
    invalidateFilter();
    emit filterChanged();
    emit countChanged();
}

void TweakFilterModel::setSearch(const QString &s)
{
    if (m_search == s) return;
    m_search = s;
    invalidateFilter();
    emit filterChanged();
    emit countChanged();
}

void TweakFilterModel::setImpact(const QString &s)
{
    if (m_impact == s) return;
    m_impact = s;
    invalidateFilter();
    emit filterChanged();
    emit countChanged();
}

void TweakFilterModel::setRiskFilter(const QString &s)
{
    const QString normalized = (s == QStringLiteral("safe") || s == QStringLiteral("medium") || s == QStringLiteral("expert")) ? s : QString();
    if (m_riskFilter == normalized) return;
    m_riskFilter = normalized;
    invalidateFilter();
    emit filterChanged();
    emit countChanged();
}

void TweakFilterModel::setEvidenceFilter(const QString &s)
{
    const QString normalized = (s == QStringLiteral("A") || s == QStringLiteral("B") || s == QStringLiteral("C")) ? s : QString();
    if (m_evidenceFilter == normalized) return;
    m_evidenceFilter = normalized;
    invalidateFilter();
    emit filterChanged();
    emit countChanged();
}

void TweakFilterModel::setHideExpert(bool v)
{
    if (m_hideExpert == v) return;
    m_hideExpert = v;
    invalidateFilter();
    emit filterChanged();
    emit countChanged();
}

bool TweakFilterModel::filterAcceptsRow(int row, const QModelIndex &parent) const
{
    const QAbstractItemModel *m = sourceModel();
    if (!m) return false;
    const QModelIndex idx = m->index(row, 0, parent);
    if (!m_category.isEmpty() && m->data(idx, TweakModel::CategoryRole).toString() != m_category)
        return false;
    const bool active = m->data(idx, TweakModel::StateRole).toString() != QLatin1String("off");
    if (m_onlyActive && !active)
        return false;
    // O que já está ativo nunca se esconde (para poder ser revertido), mesmo sem aplicar ao PC.
    if (!active && !m->data(idx, TweakModel::ApplicableRole).toBool())
        return false;
    if (m_hideExpert && !active && m->data(idx, TweakModel::RiskRole).toString() == QLatin1String("expert"))
        return false;
    if (!m_impact.isEmpty() && !m->data(idx, TweakModel::ImpactsRole).toStringList().contains(m_impact))
        return false;
    if (!m_riskFilter.isEmpty() && m->data(idx, TweakModel::RiskRole).toString() != m_riskFilter)
        return false;
    if (!m_evidenceFilter.isEmpty() && m->data(idx, TweakModel::EvidenceRole).toString() != m_evidenceFilter)
        return false;
    if (!m_search.isEmpty()) {
        const QString hay = (m->data(idx, TweakModel::TitleRole).toString() + QLatin1Char(' ')
                             + m->data(idx, TweakModel::DescriptionRole).toString() + QLatin1Char(' ')
                             + m->data(idx, TweakModel::NoteRole).toString() + QLatin1Char(' ')
                             + m->data(idx, TweakModel::CategoryRole).toString());
        if (!hay.contains(m_search, Qt::CaseInsensitive))
            return false;
    }
    return true;
}
