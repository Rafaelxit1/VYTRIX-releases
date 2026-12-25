#pragma once

#include <QObject>
#include <QSettings>
#include <QString>
#include <QStringList>

// Definições da aplicação (aparência, comportamento, segurança). Guardadas com QSettings.
class AppSettings : public QObject
{
    Q_OBJECT
    // Aparência
    Q_PROPERTY(bool darkMode READ darkMode WRITE setDarkMode NOTIFY darkModeChanged)
    Q_PROPERTY(QString accentColor READ accentColor WRITE setAccentColor NOTIFY accentColorChanged)
    Q_PROPERTY(qreal glassOpacity READ glassOpacity WRITE setGlassOpacity NOTIFY glassOpacityChanged)
    Q_PROPERTY(qreal glassBlur READ glassBlur WRITE setGlassBlur NOTIFY glassBlurChanged)
    Q_PROPERTY(QString background READ background WRITE setBackground NOTIFY backgroundChanged)   // orbs | aurora | solid
    Q_PROPERTY(QString motion READ motion WRITE setMotion NOTIFY motionChanged)                    // full | reduced | none
    Q_PROPERTY(QString corners READ corners WRITE setCorners NOTIFY cornersChanged)                // soft | normal | sharp
    Q_PROPERTY(QString density READ density WRITE setDensity NOTIFY densityChanged)                // comfortable | compact
    Q_PROPERTY(bool animations READ animations NOTIFY motionChanged)
    // Janela
    Q_PROPERTY(bool acrylic READ acrylic WRITE setAcrylic NOTIFY acrylicChanged)
    Q_PROPERTY(bool ambientBackground READ ambientBackground WRITE setAmbientBackground NOTIFY ambientBackgroundChanged)
    Q_PROPERTY(bool closeToTray READ closeToTray WRITE setCloseToTray NOTIFY closeToTrayChanged)
    Q_PROPERTY(bool introAnimation READ introAnimation WRITE setIntroAnimation NOTIFY introAnimationChanged)
    // Geral
    Q_PROPERTY(bool startWithWindows READ startWithWindows WRITE setStartWithWindows NOTIFY startWithWindowsChanged)
    Q_PROPERTY(bool startMinimized READ startMinimized WRITE setStartMinimized NOTIFY startMinimizedChanged)
    // Desempenho
    Q_PROPERTY(bool liteMode READ liteMode WRITE setLiteMode NOTIFY liteModeChanged)
    Q_PROPERTY(bool gameOverlayEnabled READ gameOverlayEnabled WRITE setGameOverlayEnabled NOTIFY gameOverlayEnabledChanged)
    // Segurança
    Q_PROPERTY(bool safeMode READ safeMode WRITE setSafeMode NOTIFY safeModeChanged)
    Q_PROPERTY(bool confirmRisky READ confirmRisky WRITE setConfirmRisky NOTIFY confirmRiskyChanged)
    // Notificações
    Q_PROPERTY(bool onlyErrors READ onlyErrors WRITE setOnlyErrors NOTIFY onlyErrorsChanged)
    Q_PROPERTY(int toastSeconds READ toastSeconds WRITE setToastSeconds NOTIFY toastSecondsChanged)
    // Informação
    Q_PROPERTY(QString dataFolder READ dataFolder CONSTANT)
    // Biblioteca de jogos
    Q_PROPERTY(QStringList favoriteGameIds READ favoriteGameIds NOTIFY favoriteGameIdsChanged)

public:
    explicit AppSettings(QObject *parent = nullptr);

    bool darkMode() const { return m_darkMode; }
    QString accentColor() const { return m_accent; }
    qreal glassOpacity() const { return m_glassOpacity; }
    qreal glassBlur() const { return m_glassBlur; }
    QString background() const { return m_background; }
    QString motion() const { return m_motion; }
    QString corners() const { return m_corners; }
    QString density() const { return m_density; }
    bool animations() const { return m_motion != QLatin1String("none") && !m_liteMode; }
    bool acrylic() const { return m_acrylic; }
    bool ambientBackground() const { return m_ambientBackground; }
    bool closeToTray() const { return m_closeToTray; }
    bool introAnimation() const { return m_introAnimation; }
    bool startWithWindows() const { return m_startWithWindows; }
    bool startMinimized() const { return m_startMinimized; }
    bool liteMode() const { return m_liteMode; }
    bool gameOverlayEnabled() const { return m_gameOverlayEnabled; }
    bool safeMode() const { return m_safeMode; }
    bool confirmRisky() const { return m_confirmRisky; }
    bool onlyErrors() const { return m_onlyErrors; }
    int toastSeconds() const { return m_toastSeconds; }
    QString dataFolder() const;
    QStringList favoriteGameIds() const { return m_favoriteGameIds; }
    Q_INVOKABLE bool isFavoriteGame(const QString &gameId) const;
    Q_INVOKABLE void toggleFavoriteGame(const QString &gameId);

    void setDarkMode(bool v);
    void setAccentColor(const QString &v);
    void setGlassOpacity(qreal v);
    void setGlassBlur(qreal v);
    void setBackground(const QString &v);
    void setMotion(const QString &v);
    void setCorners(const QString &v);
    void setDensity(const QString &v);
    void setAcrylic(bool v);
    void setAmbientBackground(bool v);
    void setCloseToTray(bool v);
    void setIntroAnimation(bool v);
    void setStartWithWindows(bool v);
    void setStartMinimized(bool v);
    void setLiteMode(bool v);
    void setGameOverlayEnabled(bool v);
    void setSafeMode(bool v);
    void setConfirmRisky(bool v);
    void setOnlyErrors(bool v);
    void setToastSeconds(int v);

    // Ações da página Settings > Avançado
    Q_INVOKABLE void openDataFolder() const;
    Q_INVOKABLE void openLogFile() const;
    Q_INVOKABLE void resetAppearance();

signals:
    void darkModeChanged();
    void accentColorChanged();
    void glassOpacityChanged();
    void glassBlurChanged();
    void backgroundChanged();
    void motionChanged();
    void cornersChanged();
    void densityChanged();
    void acrylicChanged();
    void ambientBackgroundChanged();
    void closeToTrayChanged();
    void introAnimationChanged();
    void startWithWindowsChanged();
    void startMinimizedChanged();
    void liteModeChanged();
    void gameOverlayEnabledChanged();
    void safeModeChanged();
    void confirmRiskyChanged();
    void onlyErrorsChanged();
    void toastSecondsChanged();
    void favoriteGameIdsChanged();

private:
    void applyAutostart() const;

    QSettings m_store;
    bool m_darkMode = true;
    QString m_accent = QStringLiteral("#8a3dff");
    qreal m_glassOpacity = 0.55;
    qreal m_glassBlur = 0.7;
    QString m_background = QStringLiteral("solid");
    QString m_motion = QStringLiteral("full");
    QString m_corners = QStringLiteral("normal");
    QString m_density = QStringLiteral("comfortable");
    bool m_acrylic = true;
    bool m_ambientBackground = true;
    bool m_closeToTray = true;
    bool m_introAnimation = true;
    bool m_startWithWindows = false;
    bool m_startMinimized = false;
    bool m_liteMode = false;
    bool m_gameOverlayEnabled = false;
    bool m_safeMode = false;
    bool m_confirmRisky = true;
    bool m_onlyErrors = false;
    int m_toastSeconds = 5;
    QStringList m_favoriteGameIds;
};
