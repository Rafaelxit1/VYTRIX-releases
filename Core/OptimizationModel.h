#pragma once

#include <QAbstractListModel>
#include <QList>

class Optimization;

// Modelo exposto ao QML com todas as otimizações registadas.
class OptimizationModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int activeCount READ activeCount NOTIFY activeCountChanged)
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    enum Roles {
        IdRole = Qt::UserRole + 1,
        TitleRole,
        DescriptionRole,
        StatusRole,   // "off" | "processing" | "on"
        ErrorRole
    };

    explicit OptimizationModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    void add(Optimization *opt);
    int activeCount() const;

    Q_INVOKABLE void toggle(int row, bool enable);

signals:
    void activeCountChanged();
    void countChanged();

private:
    QList<Optimization *> m_items;
};
