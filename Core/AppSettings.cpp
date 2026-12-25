#include "AppSettings.h"

#include <QColor>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QStandardPaths>
#include <QUrl>
#include <QtGlobal>

#include "Logger.h"

namespace {
const QStringList kBackgrounds{QStringLiteral("orbs"), QStringLiteral("aurora"), QStringLiteral("solid")};
const QStringList kMotions{QStringLiteral("full"), QStringLiteral("reduced"), QStringLiteral("none")};
const QStringList kCorners{QStringLiteral("soft"), QStringLiteral("normal"), QStringLiteral("sharp")};
const QStringList kDensities{QStringLiteral("comfortable"), QStringLiteral("compact")};

QString oneOf(const QString &v, const QStringList &allowed, const QString &fallback)
{
    return allowed.contains(v) ? v : fallback;
}
} // namespace

AppSettings::AppSettings(QObject *parent)
    : QObject(parent)
    , m_store(QStringLiteral("VYTRIX"), QStringLiteral("VYTRIX"))
{
    auto b = [this](const char *key, bool def) { return m_store.value(QString::fromLatin1(key), def).toBool(); };
    auto s = [this](const char *key, const QString &def) { return m_store.value(QString::fromLatin1(key), def).toString(); };

    m_darkMode = b("appearance/dark", true);
    const QColor accent(s("appearance/accent", m_accent));
    m_accent = accent.isValid() ? accent.name() : QStringLiteral("#8a3dff");
    m_glassOpacity = qBound<qreal>(0.0, m_store.value(QStringLiteral("appearance/glassOpacity"), 0.55).toReal(), 1.0);
    m_glassBlur = qBound<qreal>(0.0, m_store.value(QStringLiteral("appearance/glassBlur"), 0.7).toReal(), 1.0);
    m_background = oneOf(s("appearance/background", m_background), kBackgrounds, QStringLiteral("solid"));
    // Migração: a versão antiga guardava "animations" (bool). Se estava desligado, passa a "none".
    const QString defMotion = b("appearance/animations", true) ? QStringLiteral("full") : QStringLiteral("none");
    m_motion = oneOf(s("appearance/motion", defMotion), kMotions, QStringLiteral("full"));
    m_corners = oneOf(s("appearance/corners", m_corners), kCorners, QStringLiteral("normal"));
    m_density = oneOf(s("appearance/density", m_density), kDensities, QStringLiteral("comfortable"));
    m_acrylic = b("appearance/acrylic", true);
    m_ambientBackground = b("appearance/ambientBackground", true);
    m_closeToTray = b("general/closeToTray", true);
    m_introAnimation = b("appearance/introAnimation", true);
    m_startWithWindows = b("general/startWithWindows", false);
    m_startMinimized = b("general/startMinimized", false);
    m_liteMode = b("performance/liteMode", false);
    m_gameOverlayEnabled = b("performance/gameOverlayEnabled", false);
    m_safeMode = b("security/safeMode", false);
    m_confirmRisky = b("security/confirmRisky", true);
    m_onlyErrors = b("notifications/onlyErrors", false);
    m_toastSeconds = qBound(2, m_store.value(QStringLiteral("notifications/toastSeconds"), 5).toInt(), 15);
    m_favoriteGameIds = m_store.value(QStringLiteral("games/favorites")).toStringList();
}

bool AppSettings::isFavoriteGame(const QString &gameId) const
{
    return !gameId.isEmpty() && m_favoriteGameIds.contains(gameId);
}

void AppSettings::toggleFavoriteGame(const QString &gameId)
{
    if (gameId.isEmpty()) return;
    if (m_favoriteGameIds.contains(gameId)) m_favoriteGameIds.removeAll(gameId);
    else m_favoriteGameIds.append(gameId);
    m_store.setValue(QStringLiteral("games/favorites"), m_favoriteGameIds);
    emit favoriteGameIdsChanged();
}

QString AppSettings::dataFolder() const
{
    return QDir::toNativeSeparators(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation));
}

void AppSettings::openDataFolder() const
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    QDir().mkpath(dir);
    QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
}

void AppSettings::openLogFile() const
{
    QDesktopServices::openUrl(QUrl::fromLocalFile(Logger::logFilePath()));
}

void AppSettings::resetAppearance()
{
    setDarkMode(true);
    setAccentColor(QStringLiteral("#8a3dff"));
    setGlassOpacity(0.55);
    setGlassBlur(0.7);
    setBackground(QStringLiteral("solid"));
    setMotion(QStringLiteral("full"));
    setCorners(QStringLiteral("normal"));
    setDensity(QStringLiteral("comfortable"));
    setAcrylic(true);
    setAmbientBackground(true);
    setLiteMode(false);
}

// Iniciar com o Windows: chave Run do utilizador (não precisa de administrador).
void AppSettings::applyAutostart() const
{
#ifdef Q_OS_WIN
    QSettings run(QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run"),
                  QSettings::NativeFormat);
    const QString name = QStringLiteral("VYTRIX");
    if (m_startWithWindows) {
        QString cmd = QStringLiteral("\"%1\"").arg(QDir::toNativeSeparators(QCoreApplication::applicationFilePath()));
        if (m_startMinimized) cmd += QStringLiteral(" --tray");
        run.setValue(name, cmd);
    } else {
        run.remove(name);
    }
#endif
}

#define VX_SETTER(Type, Name, member, key, signal)                         \
    void AppSettings::set##Name(Type v)                                    \
    {                                                                      \
        if (member == v) return;                                           \
        member = v;                                                        \
        m_store.setValue(QStringLiteral(key), v);                          \
        emit signal();                                                     \
    }

VX_SETTER(bool, DarkMode, m_darkMode, "appearance/dark", darkModeChanged)
VX_SETTER(bool, Acrylic, m_acrylic, "appearance/acrylic", acrylicChanged)
VX_SETTER(bool, AmbientBackground, m_ambientBackground, "appearance/ambientBackground", ambientBackgroundChanged)
VX_SETTER(bool, CloseToTray, m_closeToTray, "general/closeToTray", closeToTrayChanged)
VX_SETTER(bool, IntroAnimation, m_introAnimation, "appearance/introAnimation", introAnimationChanged)
VX_SETTER(bool, SafeMode, m_safeMode, "security/safeMode", safeModeChanged)
VX_SETTER(bool, ConfirmRisky, m_confirmRisky, "security/confirmRisky", confirmRiskyChanged)
VX_SETTER(bool, OnlyErrors, m_onlyErrors, "notifications/onlyErrors", onlyErrorsChanged)
VX_SETTER(bool, GameOverlayEnabled, m_gameOverlayEnabled, "performance/gameOverlayEnabled", gameOverlayEnabledChanged)

void AppSettings::setAccentColor(const QString &v)
{
    const QColor c(v);
    if (!c.isValid()) return;
    const QString name = c.name();
    if (m_accent == name) return;
    m_accent = name;
    m_store.setValue(QStringLiteral("appearance/accent"), name);
    emit accentColorChanged();
}

void AppSettings::setGlassOpacity(qreal v)
{
    v = qBound<qreal>(0.0, v, 1.0);
    if (qFuzzyCompare(m_glassOpacity, v)) return;
    m_glassOpacity = v;
    m_store.setValue(QStringLiteral("appearance/glassOpacity"), v);
    emit glassOpacityChanged();
}

void AppSettings::setGlassBlur(qreal v)
{
    v = qBound<qreal>(0.0, v, 1.0);
    if (qFuzzyCompare(m_glassBlur, v)) return;
    m_glassBlur = v;
    m_store.setValue(QStringLiteral("appearance/glassBlur"), v);
    emit glassBlurChanged();
}

void AppSettings::setBackground(const QString &v)
{
    const QString n = oneOf(v, kBackgrounds, m_background);
    if (m_background == n) return;
    m_background = n;
    m_store.setValue(QStringLiteral("appearance/background"), n);
    emit backgroundChanged();
}

void AppSettings::setMotion(const QString &v)
{
    const QString n = oneOf(v, kMotions, m_motion);
    if (m_motion == n) return;
    m_motion = n;
    m_store.setValue(QStringLiteral("appearance/motion"), n);
    emit motionChanged();
}

void AppSettings::setCorners(const QString &v)
{
    const QString n = oneOf(v, kCorners, m_corners);
    if (m_corners == n) return;
    m_corners = n;
    m_store.setValue(QStringLiteral("appearance/corners"), n);
    emit cornersChanged();
}

void AppSettings::setDensity(const QString &v)
{
    const QString n = oneOf(v, kDensities, m_density);
    if (m_density == n) return;
    m_density = n;
    m_store.setValue(QStringLiteral("appearance/density"), n);
    emit densityChanged();
}

void AppSettings::setStartWithWindows(bool v)
{
    if (m_startWithWindows == v) return;
    m_startWithWindows = v;
    m_store.setValue(QStringLiteral("general/startWithWindows"), v);
    applyAutostart();
    emit startWithWindowsChanged();
}

void AppSettings::setStartMinimized(bool v)
{
    if (m_startMinimized == v) return;
    m_startMinimized = v;
    m_store.setValue(QStringLiteral("general/startMinimized"), v);
    if (m_startWithWindows) applyAutostart();   // atualiza o comando (--tray)
    emit startMinimizedChanged();
}

void AppSettings::setLiteMode(bool v)
{
    if (m_liteMode == v) return;
    m_liteMode = v;
    m_store.setValue(QStringLiteral("performance/liteMode"), v);
    emit liteModeChanged();
    emit motionChanged();   // "animations" depende do modo leve
}

void AppSettings::setToastSeconds(int v)
{
    v = qBound(2, v, 15);
    if (m_toastSeconds == v) return;
    m_toastSeconds = v;
    m_store.setValue(QStringLiteral("notifications/toastSeconds"), v);
    emit toastSecondsChanged();
}
