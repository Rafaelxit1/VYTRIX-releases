#pragma once

#include "UpdateRelease.h"

#include <QCryptographicHash>
#include <QElapsedTimer>
#include <QFile>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QTimer>

class QNetworkReply;
class QLockFile;

// Atualizador do VYTRIX: consulta as GitHub Releases, descarrega o pacote com progresso real,
// valida (tamanho + SHA-256 + estrutura do zip) e entrega a instalação ao VYTRIXUpdater.exe.
class UpdateManager final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString currentVersion READ currentVersion CONSTANT)
    Q_PROPERTY(QString latestVersion READ latestVersion NOTIFY stateChanged)
    Q_PROPERTY(State state READ state NOTIFY stateChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY stateChanged)
    Q_PROPERTY(QString errorText READ errorText NOTIFY stateChanged)
    Q_PROPERTY(QString releaseNotes READ releaseNotes NOTIFY stateChanged)
    Q_PROPERTY(QString buttonText READ buttonText NOTIFY stateChanged)
    Q_PROPERTY(bool updateAvailable READ updateAvailable NOTIFY stateChanged)
    Q_PROPERTY(bool checking READ checking NOTIFY stateChanged)
    Q_PROPERTY(bool blocking READ blocking NOTIFY stateChanged)
    Q_PROPERTY(bool hasError READ hasError NOTIFY stateChanged)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)          // 0..1, -1 = indeterminado
    Q_PROPERTY(QString progressText READ progressText NOTIFY progressChanged)
    Q_PROPERTY(bool betaChannel READ betaChannel WRITE setBetaChannel NOTIFY channelChanged)

public:
    enum State { Idle, Checking, UpToDate, Available, Downloading, Verifying, Installing, Failed };
    Q_ENUM(State)

    explicit UpdateManager(const QString &dataDirectory, QObject *parent = nullptr);
    ~UpdateManager() override;

    QString currentVersion() const;
    QString latestVersion() const { return m_release.versionText; }
    State state() const { return m_state; }
    QString statusText() const { return m_statusText; }
    QString errorText() const { return m_errorText; }
    QString releaseNotes() const { return m_release.notes; }
    QString buttonText() const;
    bool updateAvailable() const { return m_state == Available; }
    bool checking() const { return m_state == Checking; }
    bool blocking() const { return m_state == Downloading || m_state == Verifying || m_state == Installing; }
    bool hasError() const { return m_state == Failed; }
    double progress() const { return m_progress; }
    QString progressText() const { return m_progressText; }
    bool betaChannel() const { return m_beta; }
    void setBetaChannel(bool value);

    Q_INVOKABLE void checkForUpdates();     // manual: mostra o resultado
    void checkInBackground();               // arranque: discreto, falhas não incomodam
    Q_INVOKABLE void startUpdate();
    Q_INVOKABLE void dismissError();

signals:
    void stateChanged();
    void progressChanged();
    void channelChanged();
    void quitRequested();                                              // a app tem de fechar para o updater instalar
    void notice(const QString &type, const QString &title, const QString &message);

private:
    friend class UpdateManagerTestAccess;

    void setState(State s, const QString &status = {});
    void fail(const QString &message, bool backToAvailable = false);
    void setProgress(double value, const QString &text);

    void onReleasesReply(QNetworkReply *reply);
    void probeRepositoryAccess();
    void onRepoProbeReply(QNetworkReply *reply);
    void fetchManifest();
    void onManifestReply(QNetworkReply *reply);

    void beginDownload(const QUrl &url, qint64 expectedSize, const QString &sha256);
    void onDownloadReadyRead();
    void onDownloadFinished();
    void abortDownload(const QString &message);
    void verifyAndPrepare();
    void launchUpdater();
    void pollUpdaterReady();
    void applyPreviousResult();

    QNetworkRequest makeRequest(const QUrl &url, bool json) const;
    QUrl apiUrl() const;
    QUrl repoApiUrl() const;

    QNetworkAccessManager m_network;
    QPointer<QNetworkReply> m_reply;
    QString m_dataDirectory, m_updateDir;
    State m_state = Idle;
    QString m_statusText, m_errorText, m_progressText;
    double m_progress = -1;
    bool m_beta = false;
    bool m_silentCheck = true;

    vytrix::update::ReleaseInfo m_release;
    vytrix::update::ReleaseManifest m_manifest;
    QUrl m_packageUrl;

    QFile m_part;
    QCryptographicHash m_hash{QCryptographicHash::Sha256};
    qint64 m_received = 0, m_total = -1;
    QElapsedTimer m_progressClock;
    QString m_zipPath;

    QTimer m_readyTimer;
    QElapsedTimer m_readyClock;
    quintptr m_helperProcess = 0;
    QLockFile *m_lock = nullptr;
    void check(bool silent);
    void releaseLock();
};
