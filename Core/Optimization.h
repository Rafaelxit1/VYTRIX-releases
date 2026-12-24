#pragma once

#include <QObject>
#include <QString>

// Base de TODAS as otimizações do VYTRIX.
//
// Fluxo uniforme (igual para todos os toggles):
//   toggle() -> Processing -> execute() -> complete(verificado?) -> On/Off
// Se a verificação falhar, volta ao estado anterior e guarda o motivo.
// Cada otimização real (Fase 03+) herda desta classe e implementa execute().
class Optimization : public QObject
{
    Q_OBJECT
public:
    enum class Status { Off, Processing, On };
    Q_ENUM(Status)

    Optimization(QString id, QString title, QString description, QObject *parent = nullptr);

    QString id() const { return m_id; }
    QString title() const { return m_title; }
    QString description() const { return m_description; }
    Status status() const { return m_status; }
    QString lastError() const { return m_lastError; }

    // Pede a alteração. Devolve false se já estiver em processamento.
    bool toggle(bool enable);

signals:
    void statusChanged();
    void finished(const QString &id, const QString &title, bool ok, const QString &message);

protected:
    // Executa a alteração (pode ser assíncrona). Tem de chamar complete() no fim.
    virtual void execute(bool enable) = 0;

    // verified = true só se o estado real do sistema foi confirmado depois da alteração.
    void complete(bool verified, const QString &error = QString());

private:
    void setStatus(Status s);

    QString m_id;
    QString m_title;
    QString m_description;
    QString m_lastError;
    Status m_status = Status::Off;
    Status m_previous = Status::Off;
    bool m_target = false;
};
