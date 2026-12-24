#pragma once

#include <QObject>
#include <QString>

// Centro de notificações. type: "success" | "error" | "info" | "warning".
class NotificationCenter : public QObject
{
    Q_OBJECT
public:
    explicit NotificationCenter(QObject *parent = nullptr) : QObject(parent) {}

    Q_INVOKABLE void post(const QString &type, const QString &title, const QString &message);

signals:
    void posted(const QString &type, const QString &title, const QString &message);
};
