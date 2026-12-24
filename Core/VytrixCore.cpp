#include "VytrixCore.h"

#include <QCoreApplication>
#include <QFontDatabase>

#include "System/Elevation.h"

VytrixCore::VytrixCore(QObject *parent)
    : QObject(parent)
{
}

QString VytrixCore::version() const
{
    return QCoreApplication::applicationVersion();
}

void VytrixCore::registerOptimization(Optimization *opt)
{
    m_optimizations.add(opt);

    connect(opt, &Optimization::finished, this,
            [this](const QString &, const QString &title, bool ok, const QString &message) {
                m_notifications.post(ok ? QStringLiteral("success") : QStringLiteral("error"),
                                     title, message);
            });
}

QString VytrixCore::iconFont() const
{
    // Windows 11 tem "Segoe Fluent Icons"; o Windows 10 só tem "Segoe MDL2 Assets" (mesmos códigos).
    const QStringList families = QFontDatabase::families();
    if (families.contains(QStringLiteral("Segoe Fluent Icons")))
        return QStringLiteral("Segoe Fluent Icons");
    return QStringLiteral("Segoe MDL2 Assets");
}

void VytrixCore::quit()
{
    m_quitting = true;
    emit quittingChanged();
    QCoreApplication::quit();
}

bool VytrixCore::isAdmin() const
{
    return Elevation::isAdmin();
}

void VytrixCore::restartAsAdmin()
{
    if (Elevation::isAdmin()) return;
    if (Elevation::relaunchAsAdmin())
        quit();  // a nova instância (--elevated) espera por esta fechar
    else
        m_notifications.post(QStringLiteral("info"), QStringLiteral("Administrador"),
                             QStringLiteral("Pedido cancelado. O VYTRIX continua sem privilégios de administrador."));
}
