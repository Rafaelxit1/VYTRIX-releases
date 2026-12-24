#include "OptimizationModel.h"

#include "Optimization.h"

OptimizationModel::OptimizationModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

int OptimizationModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(m_items.size());
}

QVariant OptimizationModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_items.size())
        return {};

    const Optimization *o = m_items.at(index.row());
    switch (role) {
    case IdRole:          return o->id();
    case TitleRole:       return o->title();
    case DescriptionRole: return o->description();
    case ErrorRole:       return o->lastError();
    case StatusRole:
        switch (o->status()) {
        case Optimization::Status::On:         return QStringLiteral("on");
        case Optimization::Status::Processing: return QStringLiteral("processing");
        default:                               return QStringLiteral("off");
        }
    default: return {};
    }
}

QHash<int, QByteArray> OptimizationModel::roleNames() const
{
    return {
        {IdRole, "optId"},
        {TitleRole, "title"},
        {DescriptionRole, "description"},
        {StatusRole, "optStatus"},
        {ErrorRole, "lastError"},
    };
}

void OptimizationModel::add(Optimization *opt)
{
    const int row = static_cast<int>(m_items.size());
    beginInsertRows({}, row, row);
    opt->setParent(this);
    m_items.append(opt);
    endInsertRows();

    connect(opt, &Optimization::statusChanged, this, [this, opt] {
        const int r = static_cast<int>(m_items.indexOf(opt));
        if (r >= 0)
            emit dataChanged(index(r), index(r));
        emit activeCountChanged();
    });

    emit countChanged();
    emit activeCountChanged();
}

int OptimizationModel::activeCount() const
{
    int n = 0;
    for (const Optimization *o : m_items)
        if (o->status() == Optimization::Status::On)
            ++n;
    return n;
}

void OptimizationModel::toggle(int row, bool enable)
{
    if (row < 0 || row >= m_items.size())
        return;
    m_items.at(row)->toggle(enable);
}
