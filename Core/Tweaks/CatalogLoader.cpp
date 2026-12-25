#include "CatalogLoader.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

using namespace vx;

namespace CatalogLoader {

std::vector<TweakDef> load(const QString &resourcePath, QString *error)
{
    std::vector<TweakDef> out;
    QFile f(resourcePath);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error) *error = QStringLiteral("catálogo não encontrado: %1").arg(resourcePath);
        return out;
    }
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &pe);
    if (!doc.isObject()) {
        if (error) *error = QStringLiteral("catálogo inválido: %1").arg(pe.errorString());
        return out;
    }

    const QJsonArray tweaks = doc.object().value(QStringLiteral("tweaks")).toArray();
    for (const QJsonValue &tv : tweaks) {
        const QJsonObject t = tv.toObject();
        TweakDef d;
        d.id = t.value(QStringLiteral("id")).toString().toStdString();
        d.category = t.value(QStringLiteral("category")).toString().toStdString();
        d.title = t.value(QStringLiteral("title")).toString().toStdString();
        d.description = t.value(QStringLiteral("description")).toString().toStdString();
        d.note = t.value(QStringLiteral("note")).toString().toStdString();
        d.reboot = t.value(QStringLiteral("reboot")).toBool();
        const QString risk = t.value(QStringLiteral("risk")).toString();
        const QString evidence = t.value(QStringLiteral("evidence")).toString();
        d.evidence = evidence.isEmpty() ? 'C' : evidence.at(0).toLatin1();
        for (const QJsonValue &v : t.value(QStringLiteral("impacts")).toArray())
            d.impacts.push_back(v.toString().toStdString());
        for (const QJsonValue &v : t.value(QStringLiteral("sources")).toArray())
            d.sources.push_back(v.toString().toStdString());
        const QJsonObject needs = t.value(QStringLiteral("needs")).toObject();
        d.needs.gpu = needs.value(QStringLiteral("gpu")).toString().toStdString();
        d.needs.laptop = needs.value(QStringLiteral("laptop")).toString().toStdString();
        d.needs.minBuild = needs.value(QStringLiteral("minBuild")).toInt();
        d.risk = risk == QLatin1String("expert") ? Risk::Expert
               : risk == QLatin1String("medium") ? Risk::Medium : Risk::Safe;

        bool valid = !d.id.empty();
        for (const QJsonValue &ov : t.value(QStringLiteral("ops")).toArray()) {
            const QJsonObject o = ov.toObject();
            RegOp op;
            const QString hive = o.value(QStringLiteral("hive")).toString();
            op.key.hive = hive == QLatin1String("HKLM") ? Hive::HKLM : hive == QLatin1String("NVDRS") ? Hive::NvDrs : Hive::HKCU;
            op.key.path = o.value(QStringLiteral("key")).toString().toStdString();
            op.key.name = o.value(QStringLiteral("name")).toString().toStdString();
            const QString type = o.value(QStringLiteral("type")).toString();
            const QJsonValue val = o.value(QStringLiteral("value"));
            if (type == QLatin1String("sz")) {
                op.target = RegValue::str(val.toString().toStdString());
            } else if (type == QLatin1String("qword")) {
                op.target = RegValue::qword(static_cast<uint64_t>(val.toDouble()));
            } else if (type == QLatin1String("dword")) {
                op.target = RegValue::dword(static_cast<uint32_t>(val.toDouble()));
            } else {
                valid = false;
            }
            if (op.key.path.empty() || op.key.name.empty()) valid = false;
            d.ops.push_back(std::move(op));
        }
        if (valid && !d.ops.empty())
            out.push_back(std::move(d));
        else if (error)
            *error = QStringLiteral("tweak ignorado por estar mal definido: %1").arg(QString::fromStdString(d.id));
    }
    return out;
}

} // namespace CatalogLoader
