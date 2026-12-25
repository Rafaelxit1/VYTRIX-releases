#pragma once
// Conversões C++ puro -> QVariant para a interface (um valor sem medição é marcado, nunca 0 ms).
#include <QVariantMap>

#include "NetStats.h"

inline QVariantMap summaryToMap(const vx::net::Summary &s)
{
    QVariantMap m;
    m.insert(QStringLiteral("sent"), static_cast<qulonglong>(s.sent));
    m.insert(QStringLiteral("received"), static_cast<qulonglong>(s.received));
    m.insert(QStringLiteral("hasRtt"), s.hasRtt);
    m.insert(QStringLiteral("medianMs"), s.hasRtt ? s.medianMs : -1.0);
    m.insert(QStringLiteral("p95Ms"), s.hasRtt ? s.p95Ms : -1.0);
    m.insert(QStringLiteral("minMs"), s.hasRtt ? s.minMs : -1.0);
    m.insert(QStringLiteral("maxMs"), s.hasRtt ? s.maxMs : -1.0);
    m.insert(QStringLiteral("jitterMs"), s.hasRtt && s.received > 1 ? s.jitterMs : -1.0);
    m.insert(QStringLiteral("lossPct"), s.sent ? s.lossPct : -1.0);
    return m;
}

#include <QVariantList>

// Procura um adaptador (lista de NetworkManager::adapters) por GUID, sem distinguir maiúsculas.
inline QVariantMap findAdapterByGuid(const QVariantList &adapters, const QString &guid)
{
    if (guid.isEmpty()) return {};
    for (const QVariant &v : adapters) {
        const QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString().compare(guid, Qt::CaseInsensitive) == 0) return m;
    }
    return {};
}
