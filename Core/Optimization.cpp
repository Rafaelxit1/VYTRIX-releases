#include "Optimization.h"

#include <QDebug>

Optimization::Optimization(QString id, QString title, QString description, QObject *parent)
    : QObject(parent)
    , m_id(std::move(id))
    , m_title(std::move(title))
    , m_description(std::move(description))
{
}

bool Optimization::toggle(bool enable)
{
    if (m_status == Status::Processing)
        return false;

    m_previous = m_status;
    m_target = enable;
    m_lastError.clear();
    setStatus(Status::Processing);
    qInfo() << "[opt]" << m_id << (enable ? "ativar" : "desativar");
    execute(enable);
    return true;
}

void Optimization::complete(bool verified, const QString &error)
{
    if (m_status != Status::Processing)
        return;

    if (verified) {
        setStatus(m_target ? Status::On : Status::Off);
        const QString msg = m_target ? QStringLiteral("Ativado e verificado.")
                                     : QStringLiteral("Desativado e verificado.");
        qInfo() << "[opt]" << m_id << "ok";
        emit finished(m_id, m_title, true, msg);
    } else {
        m_lastError = error.isEmpty() ? QStringLiteral("Falha desconhecida.") : error;
        setStatus(m_previous);
        qWarning() << "[opt]" << m_id << "falhou:" << m_lastError;
        emit finished(m_id, m_title, false, m_lastError);
    }
}

void Optimization::setStatus(Status s)
{
    m_status = s;
    emit statusChanged();
}
