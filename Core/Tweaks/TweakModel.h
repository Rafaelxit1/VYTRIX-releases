#pragma once

#include <QAbstractListModel>
#include <QHash>
#include <QSortFilterProxyModel>
#include <QStringList>
#include <QVariantList>
#include <vector>

#include "TweakEngine.h"

class NotificationCenter;
class AppSettings;

// Liga o motor de tweaks (C++ puro) à interface QML.
// Cada linha = um tweak do catálogo. O estado mostrado vem SEMPRE do registo real.
class TweakModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int activeCount READ activeCount NOTIFY changed)
    Q_PROPERTY(int driftCount READ driftCount NOTIFY changed)
    Q_PROPERTY(bool isAdmin READ isAdmin NOTIFY changed)
    Q_PROPERTY(QStringList categories READ categories CONSTANT)
    Q_PROPERTY(QVariantList history READ history NOTIFY changed)

public:
    enum Roles {
        IdRole = Qt::UserRole + 1,
        TitleRole,
        DescriptionRole,
        NoteRole,
        CategoryRole,
        RiskRole,        // "safe" | "medium" | "expert"
        StateRole,       // "off" | "on" | "drift"
        RebootRole,
        NeedsAdminRole,
        ErrorRole,
        EvidenceRole,    // "A" | "B" | "C"
        ImpactsRole,     // QStringList
        ApplicableRole,  // bool
        WhyNotRole       // motivo quando não se aplica
    };

    TweakModel(vx::TweakEngine &engine, vx::IRegistry &reg, vx::IStateStore &store,
               NotificationCenter *notifications, AppSettings *settings,
               const vx::HwProfile &hw, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int activeCount() const;
    int driftCount() const;
    bool isAdmin() const;
    QStringList categories() const { return m_categories; }
    QVariantList history();

    Q_INVOKABLE bool toggleId(const QString &id, bool enable);
    Q_INVOKABLE bool isActiveId(const QString &id) const;
    Q_INVOKABLE bool isApplicableId(const QString &id) const;
    Q_INVOKABLE bool needsAdminId(const QString &id) const;
    Q_INVOKABLE QString stateId(const QString &id) const;
    Q_INVOKABLE QString titleId(const QString &id) const;
    Q_INVOKABLE void fixDriftId(const QString &id);
    Q_INVOKABLE QString detailsId(const QString &id);
    Q_INVOKABLE void revertAll();
    bool restoreAllManagedChanges(QString *error = nullptr);
    Q_INVOKABLE void refresh();

signals:
    void changed();
    void adminRequired();

private:
    int rowOf(const QString &id) const;
    void rowChanged(int row);
    void notify(const QString &type, const QString &title, const QString &body);
    bool blockedByAdmin(int row);

    vx::TweakEngine &m_engine;
    vx::IRegistry &m_reg;
    vx::IStateStore &m_store;
    NotificationCenter *m_notifications;
    AppSettings *m_settings;
    vx::HwProfile m_hw;
    QStringList m_categories;
    std::vector<vx::TweakState> m_states;
    QHash<QString, QString> m_errors;
};

// Vista filtrada: por categoria e/ou só os tweaks ativos (Restore Center).
class TweakFilterModel : public QSortFilterProxyModel
{
    Q_OBJECT
    Q_PROPERTY(QString category READ category WRITE setCategory NOTIFY filterChanged)
    Q_PROPERTY(bool onlyActive READ onlyActive WRITE setOnlyActive NOTIFY filterChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(QString search READ search WRITE setSearch NOTIFY filterChanged)
    Q_PROPERTY(QString impact READ impact WRITE setImpact NOTIFY filterChanged)
    Q_PROPERTY(QString riskFilter READ riskFilter WRITE setRiskFilter NOTIFY filterChanged)
    Q_PROPERTY(QString evidenceFilter READ evidenceFilter WRITE setEvidenceFilter NOTIFY filterChanged)
    Q_PROPERTY(bool hideExpert READ hideExpert WRITE setHideExpert NOTIFY filterChanged)

public:
    explicit TweakFilterModel(QObject *parent = nullptr);

    QString category() const { return m_category; }
    void setCategory(const QString &c);
    bool onlyActive() const { return m_onlyActive; }
    void setOnlyActive(bool v);
    int count() const { return rowCount(); }
    QString search() const { return m_search; }
    void setSearch(const QString &s);
    QString impact() const { return m_impact; }
    void setImpact(const QString &s);
    QString riskFilter() const { return m_riskFilter; }
    void setRiskFilter(const QString &s);
    QString evidenceFilter() const { return m_evidenceFilter; }
    void setEvidenceFilter(const QString &s);
    bool hideExpert() const { return m_hideExpert; }
    void setHideExpert(bool v);

signals:
    void filterChanged();
    void countChanged();

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const override;

private:
    QString m_category;   // vazio = todas
    bool m_onlyActive = false;
    QString m_search;
    QString m_impact;      // vazio = todos (fps, latency, input, boot, privacy…)
    QString m_riskFilter;  // safe | medium | expert | vazio
    QString m_evidenceFilter; // A | B | C | vazio
    bool m_hideExpert = false;
};
