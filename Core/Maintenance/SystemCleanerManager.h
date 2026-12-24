#pragma once

#include <QObject>
#include <QFutureWatcher>
#include <QProcess>
#include <QVariantList>
#include <QVariantMap>
#include <QString>
#include <QStringList>
#include <QVector>

class SystemCleanerManager final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList categories READ categories NOTIFY categoriesChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(bool dismBusy READ dismBusy NOTIFY dismBusyChanged)
    Q_PROPERTY(bool isAdmin READ isAdmin CONSTANT)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString dismOutput READ dismOutput NOTIFY dismOutputChanged)
    Q_PROPERTY(qulonglong totalBytes READ totalBytes NOTIFY categoriesChanged)
    Q_PROPERTY(int totalFiles READ totalFiles NOTIFY categoriesChanged)

public:
    explicit SystemCleanerManager(QObject *parent = nullptr);

    QVariantList categories() const { return m_categories; }
    bool busy() const { return m_busy; }
    bool dismBusy() const { return m_dismBusy; }
    bool isAdmin() const;
    QString status() const { return m_status; }
    QString dismOutput() const { return m_dismOutput; }
    qulonglong totalBytes() const { return m_totalBytes; }
    int totalFiles() const { return m_totalFiles; }

    Q_INVOKABLE void scan();
    Q_INVOKABLE void cleanSelected(const QStringList &targetIds);
    Q_INVOKABLE bool analyzeComponentStore();
    Q_INVOKABLE bool startComponentCleanup();
    Q_INVOKABLE void openStorageSense();

signals:
    void categoriesChanged();
    void busyChanged();
    void dismBusyChanged();
    void statusChanged();
    void dismOutputChanged();
    void operationFinished(bool success, const QString &title, const QString &message);

private:
    void setBusy(bool value);
    void setStatus(const QString &value);
    void startDism(const QStringList &arguments, const QString &title);
    void updateTotals();

    QVariantList m_categories;
    QFutureWatcher<QVariantList> m_scanWatcher;
    QFutureWatcher<QVariantMap> m_cleanWatcher;
    QProcess m_dismProcess;
    bool m_busy = false;
    bool m_dismBusy = false;
    QString m_status = QStringLiteral("Pronto para analisar caches conhecidos.");
    QString m_dismOutput;
    QString m_dismTitle;
    qulonglong m_totalBytes = 0;
    int m_totalFiles = 0;
};
