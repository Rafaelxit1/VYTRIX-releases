#include "UpdateManager.h"

#include "SemVer.h"
#include "Sha256.h"
#include "UpdateInstaller.h"
#include "UpdatePolicy.h"
#include "ZipPackage.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLockFile>
#include <QLoggingCategory>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSettings>
#include <QStorageInfo>
#include <QTemporaryFile>
#include <QtConcurrent>

#ifdef Q_OS_WIN
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#endif

using namespace vytrix::update;

Q_LOGGING_CATEGORY(lcUpdate, "vytrix.update")

namespace {
constexpr qint64 kMaxApiBytes = 2 * 1024 * 1024;
constexpr qint64 kMaxManifestBytes = 256 * 1024;
constexpr qint64 kMaxPackageBytes = 1024LL * 1024 * 1024;
constexpr int kInactivityTimeoutMs = 30000;

QString formatBytes(qint64 b)
{
    if (b < 1024 * 1024) return QStringLiteral("%1 KB").arg(b / 1024);
    return QStringLiteral("%1 MB").arg(static_cast<double>(b) / (1024.0 * 1024.0), 0, 'f', 1);
}

QString networkMessage(QNetworkReply *reply)
{
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status == 403 || status == 429) {
        if (reply->rawHeader("x-ratelimit-remaining") == "0" || reply->hasRawHeader("retry-after"))
            return QStringLiteral("O GitHub limitou temporariamente os pedidos. Tenta novamente mais tarde.");
        return QStringLiteral("O GitHub recusou o pedido (%1).").arg(status);
    }
    if (status >= 400) return QStringLiteral("O servidor respondeu com o erro %1.").arg(status);
    switch (reply->error()) {
    case QNetworkReply::TimeoutError:
    case QNetworkReply::OperationCanceledError:
        return QStringLiteral("A ligação demorou demasiado tempo.");
    case QNetworkReply::HostNotFoundError:
    case QNetworkReply::ConnectionRefusedError:
    case QNetworkReply::RemoteHostClosedError:
    case QNetworkReply::TemporaryNetworkFailureError:
    case QNetworkReply::NetworkSessionFailedError:
    case QNetworkReply::UnknownNetworkError:
        return QStringLiteral("Sem ligação à Internet ou ligação interrompida.");
    case QNetworkReply::SslHandshakeFailedError:
        return QStringLiteral("Não foi possível estabelecer uma ligação segura (HTTPS).");
    default:
        return QStringLiteral("Falha de rede: %1").arg(reply->errorString());
    }
}

QString validateZipFile(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return QStringLiteral("Não foi possível ler o pacote descarregado.");
    const QByteArray data = f.readAll();
    f.close();
    ZipPackage pkg;
    if (!pkg.open(reinterpret_cast<const unsigned char *>(data.constData()), static_cast<std::size_t>(data.size()),
                  requiredPackageFiles()))
        return QString::fromStdString(pkg.error());
    return {};
}

#ifdef Q_OS_WIN
bool processIsElevated()
{
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return false;
    TOKEN_ELEVATION e{};
    DWORD got = 0;
    const bool ok = GetTokenInformation(token, TokenElevation, &e, sizeof e, &got) && e.TokenIsElevated;
    CloseHandle(token);
    return ok;
}

bool vytrixServiceInstalled()
{
    SC_HANDLE scm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (!scm) return false;
    SC_HANDLE svc = OpenServiceW(scm, L"VYTRIXService", SERVICE_QUERY_STATUS);
    const bool exists = svc != nullptr || GetLastError() == ERROR_ACCESS_DENIED;
    if (svc) CloseServiceHandle(svc);
    CloseServiceHandle(scm);
    return exists;
}

struct LaunchResult { bool ok = false; bool cancelled = false; QString error; quintptr process = 0; };

LaunchResult launchHelper(const QString &helperPath, const QStringList &args, bool elevate)
{
    LaunchResult r;
    QString params;
    for (const QString &a : args) {
        QString q = a;
        q.replace(QLatin1Char('"'), QString());
        params += QLatin1Char('"') + q + QLatin1Char('"') + QLatin1Char(' ');
    }
    const std::wstring file = QDir::toNativeSeparators(helperPath).toStdWString();
    const std::wstring dir = QDir::toNativeSeparators(QFileInfo(helperPath).absolutePath()).toStdWString();
    const std::wstring wparams = params.trimmed().toStdWString();
    SHELLEXECUTEINFOW sei{};
    sei.cbSize = sizeof sei;
    sei.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI;
    sei.lpVerb = elevate ? L"runas" : L"open";
    sei.lpFile = file.c_str();
    sei.lpParameters = wparams.c_str();
    sei.lpDirectory = dir.c_str();
    sei.nShow = SW_HIDE;
    if (!ShellExecuteExW(&sei)) {
        const DWORD err = GetLastError();
        r.cancelled = err == ERROR_CANCELLED;
        r.error = r.cancelled ? QStringLiteral("A autorização de administrador foi recusada. A atualização não foi instalada.")
                              : QStringLiteral("Não foi possível iniciar o instalador da atualização (erro %1).").arg(err);
        return r;
    }
    r.ok = true;
    r.process = reinterpret_cast<quintptr>(sei.hProcess);
    return r;
}
#endif
}

UpdateManager::UpdateManager(const QString &dataDirectory, QObject *parent)
    : QObject(parent), m_dataDirectory(dataDirectory), m_updateDir(dataDirectory + QStringLiteral("/Update"))
{
    QDir().mkpath(m_updateDir);
    m_beta = QSettings().value(QStringLiteral("update/betaChannel"), false).toBool();
    m_network.setAutoDeleteReplies(false);
    m_readyTimer.setInterval(250);
    connect(&m_readyTimer, &QTimer::timeout, this, &UpdateManager::pollUpdaterReady);

    // Depois de arrancar: mostrar o resultado de uma atualização anterior e limpar restos.
    QTimer::singleShot(1200, this, &UpdateManager::applyPreviousResult);
    const QString appDir = QCoreApplication::applicationDirPath();
    (void)QtConcurrent::run([appDir] { InstallTransaction::cleanLeftovers(std::filesystem::path(appDir.toStdWString())); });
}

UpdateManager::~UpdateManager()
{
    if (m_reply) { m_reply->abort(); }
    releaseLock();
}

QString UpdateManager::currentVersion() const
{
    return QCoreApplication::applicationVersion();
}

QString UpdateManager::buttonText() const
{
    return m_release.versionText.isEmpty() ? QStringLiteral("Update") : QStringLiteral("Update · v%1").arg(m_release.versionText);
}

void UpdateManager::setBetaChannel(bool value)
{
    if (m_beta == value) return;
    m_beta = value;
    QSettings().setValue(QStringLiteral("update/betaChannel"), value);
    emit channelChanged();
    if (!blocking()) check(false);
}

void UpdateManager::setState(State s, const QString &status)
{
    m_state = s;
    if (!status.isEmpty()) m_statusText = status;
    if (s != Failed) m_errorText.clear();
    emit stateChanged();
}

void UpdateManager::setProgress(double value, const QString &text)
{
    if (qFuzzyCompare(m_progress + 2, value + 2) && m_progressText == text) return;
    m_progress = value;
    m_progressText = text;
    emit progressChanged();
}

void UpdateManager::fail(const QString &message, bool backToAvailable)
{
    qCWarning(lcUpdate) << "Atualização:" << message;
    m_readyTimer.stop();
    releaseLock();
    m_errorText = message;
    setProgress(-1, QString());
    if (backToAvailable) {
        // Erro recuperável: o botão Update continua disponível e a faixa mostra o motivo.
        m_state = Failed;
        m_statusText = message;
        emit stateChanged();
    } else {
        setState(Failed, message);
    }
    emit notice(QStringLiteral("error"), QStringLiteral("Atualização"), message);
}

void UpdateManager::dismissError()
{
    if (m_state != Failed) return;
    m_errorText.clear();
    // Se já conhecemos uma versão mais recente, o botão Update volta a aparecer.
    setState(m_release.versionText.isEmpty() || m_manifest.sha256.isEmpty() ? Idle : Available,
             m_release.versionText.isEmpty() ? QString() : QStringLiteral("Atualização disponível: v%1").arg(m_release.versionText));
}

void UpdateManager::releaseLock()
{
    if (m_lock) { m_lock->unlock(); delete m_lock; m_lock = nullptr; }
}

QUrl UpdateManager::apiUrl() const
{
#ifdef VYTRIX_UPDATE_TESTING
    const QByteArray override = qgetenv("VYTRIX_UPDATE_TEST_API");
    if (!override.isEmpty()) return QUrl(QString::fromUtf8(override));
#endif
    const QString base = QStringLiteral("https://api.github.com/repos/%1/%2/releases")
                             .arg(QString::fromLatin1(kRepoOwner), QString::fromLatin1(kRepoName));
    return QUrl(m_beta ? base + QStringLiteral("?per_page=20") : base + QStringLiteral("/latest"));
}

QUrl UpdateManager::repoApiUrl() const
{
#ifdef VYTRIX_UPDATE_TESTING
    const QByteArray repoOverride = qgetenv("VYTRIX_UPDATE_TEST_REPO");
    if (!repoOverride.isEmpty()) return QUrl(QString::fromUtf8(repoOverride));
    const QByteArray apiOverride = qgetenv("VYTRIX_UPDATE_TEST_API");
    if (!apiOverride.isEmpty()) {
        QUrl url(QString::fromUtf8(apiOverride));
        url.setPath(QStringLiteral("/repo"));
        url.setQuery(QString());
        return url;
    }
#endif
    return QUrl(QStringLiteral("https://api.github.com/repos/%1/%2")
                    .arg(QString::fromLatin1(kRepoOwner), QString::fromLatin1(kRepoName)));
}

QNetworkRequest UpdateManager::makeRequest(const QUrl &url, bool json) const
{
    QNetworkRequest req(url);
    req.setRawHeader("User-Agent", QByteArray("VYTRIX/") + currentVersion().toUtf8());
    req.setRawHeader("Accept", json ? "application/vnd.github+json" : "application/octet-stream");
    req.setRawHeader("X-GitHub-Api-Version", "2022-11-28");
    req.setRawHeader("Accept-Encoding", "identity");
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setTransferTimeout(kInactivityTimeoutMs);
    return req;
}

void UpdateManager::checkForUpdates() { check(false); }
void UpdateManager::checkInBackground() { check(true); }

void UpdateManager::check(bool silent)
{
    if (blocking() || m_state == Checking) return;
    m_silentCheck = silent;
    m_release = {};
    m_manifest = {};
    setState(Checking, QStringLiteral("A procurar atualizações…"));

    QNetworkReply *reply = m_network.get(makeRequest(apiUrl(), true));
    m_reply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply] { onReleasesReply(reply); });
}

void UpdateManager::onReleasesReply(QNetworkReply *reply)
{
    reply->deleteLater();
    if (m_state != Checking || reply != m_reply) return;
    auto quietFail = [&](const QString &msg) {
        qCInfo(lcUpdate) << "Verificação de atualizações:" << msg;
        setState(Idle, msg);
        if (!m_silentCheck) emit notice(QStringLiteral("info"), QStringLiteral("Atualizações"), msg);
    };

    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    // 404 em /releases/latest tanto pode ser "ainda não há release" como repositório privado
    // (o GitHub esconde repositórios privados atrás de 404 quando o pedido não está autenticado).
    if (status == 404) {
        probeRepositoryAccess();
        return;
    }
    if (reply->error() != QNetworkReply::NoError || status != 200) { quietFail(networkMessage(reply)); return; }

    const QByteArray body = reply->read(kMaxApiBytes + 1);
    if (body.size() > kMaxApiBytes) { quietFail(QStringLiteral("Resposta do GitHub demasiado grande.")); return; }
    const QJsonDocument doc = QJsonDocument::fromJson(body);
    QJsonArray releases;
    if (doc.isArray()) releases = doc.array();
    else if (doc.isObject()) releases.append(doc.object());
    else { quietFail(QStringLiteral("Resposta inválida do GitHub.")); return; }

    ReleaseInfo latest;
    if (!pickLatestRelease(releases, m_beta, &latest)) {
        setState(UpToDate, QStringLiteral("Ainda não há versões publicadas."));
        return;
    }
    SemVer current;
    if (!parseSemVer(currentVersion().toStdString(), &current)) { quietFail(QStringLiteral("A versão instalada não é válida.")); return; }
    if (compareSemVer(latest.version, current) <= 0) {
        setState(UpToDate, QStringLiteral("O VYTRIX está atualizado (v%1).").arg(currentVersion()));
        return;
    }
    // O pacote e o manifesto têm de existir antes de oferecer a atualização.
    if (!latest.findAsset(QString::fromLatin1(kPackageAsset)) || !latest.findAsset(QString::fromLatin1(kManifestAsset))) {
        setState(UpToDate, QStringLiteral("A versão v%1 ainda não tem o pacote de atualização disponível.").arg(latest.versionText));
        return;
    }
    m_release = latest;
    fetchManifest();
}

void UpdateManager::probeRepositoryAccess()
{
    QNetworkReply *reply = m_network.get(makeRequest(repoApiUrl(), true));
    m_reply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply] { onRepoProbeReply(reply); });
}

void UpdateManager::onRepoProbeReply(QNetworkReply *reply)
{
    reply->deleteLater();
    if (m_state != Checking || reply != m_reply) return;

    auto quietFail = [&](const QString &msg) {
        qCInfo(lcUpdate) << "Verificação de atualizações:" << msg;
        setState(Idle, msg);
        if (!m_silentCheck) emit notice(QStringLiteral("info"), QStringLiteral("Atualizações"), msg);
    };

    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status == 200) {
        setState(UpToDate, m_beta ? QStringLiteral("Ainda não há versões publicadas.")
                                  : QStringLiteral("Ainda não há versões estáveis publicadas."));
        return;
    }
    if (status == 404) {
        const QString msg = QStringLiteral(
            "O GitHub recusou o acesso às releases de %1/%2. "
            "Pedidos sem autenticação recebem 404 quando o repositório é privado. "
            "Torna o repositório público para o atualizador funcionar.")
                                .arg(QString::fromLatin1(kRepoOwner), QString::fromLatin1(kRepoName));
        qCWarning(lcUpdate) << msg;
        setState(Idle, msg);
        // Mesmo na verificação de arranque: sem isto o botão Update nunca aparece e ninguém percebe porquê.
        emit notice(QStringLiteral("warning"), QStringLiteral("Atualizações indisponíveis"), msg);
        return;
    }
    if (reply->error() != QNetworkReply::NoError || status != 200) {
        quietFail(networkMessage(reply));
        return;
    }
}

void UpdateManager::fetchManifest()
{
    const ReleaseAsset *asset = m_release.findAsset(QString::fromLatin1(kManifestAsset));
    QString why;
    if (!asset || !isTrustedAssetUrl(asset->url, m_release.tag, &why)) {
        m_release = {};
        setState(Idle, why.isEmpty() ? QStringLiteral("Manifesto da release não encontrado.") : why);
        return;
    }
    QNetworkReply *reply = m_network.get(makeRequest(asset->url, false));
    m_reply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply] { onManifestReply(reply); });
}

void UpdateManager::onManifestReply(QNetworkReply *reply)
{
    reply->deleteLater();
    if (m_state != Checking || reply != m_reply) return;
    auto quietFail = [&](const QString &msg) {
        m_release = {};
        setState(Idle, msg);
        if (!m_silentCheck) emit notice(QStringLiteral("info"), QStringLiteral("Atualizações"), msg);
    };
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (reply->error() != QNetworkReply::NoError || status != 200) { quietFail(networkMessage(reply)); return; }
    const QByteArray body = reply->read(kMaxManifestBytes + 1);
    QString err;
    ReleaseManifest manifest;
    const ReleaseAsset *pkg = nullptr;
    if (!parseManifest(body, &manifest, &err) || !validateManifest(manifest, m_release, &pkg, &err)) {
        quietFail(QStringLiteral("A atualização v%1 foi ignorada: %2").arg(m_release.versionText, err));
        return;
    }
    m_manifest = manifest;
    m_packageUrl = pkg->url;
    if (m_release.notes.isEmpty()) m_release.notes = manifest.notes;
    setState(Available, QStringLiteral("Atualização disponível: v%1").arg(m_release.versionText));
    emit notice(QStringLiteral("info"), QStringLiteral("Atualização disponível"),
                QStringLiteral("O VYTRIX v%1 já pode ser instalado.").arg(m_release.versionText));
}

void UpdateManager::startUpdate()
{
    if (m_state != Available) return;      // segundo clique / estado errado: ignorado
    if (m_lock) return;

    m_lock = new QLockFile(m_updateDir + QStringLiteral("/update.lock"));
    m_lock->setStaleLockTime(15 * 60 * 1000);
    if (!m_lock->tryLock(0)) { delete m_lock; m_lock = nullptr; fail(QStringLiteral("Já existe uma atualização em curso."), true); return; }

    const QStorageInfo disk(m_updateDir);
    if (disk.isValid() && disk.bytesAvailable() < m_manifest.size * 3 + 64 * 1024 * 1024) {
        fail(QStringLiteral("Não há espaço livre suficiente no disco para a atualização."), true);
        return;
    }
    beginDownload(m_packageUrl, m_manifest.size, m_manifest.sha256);
}

void UpdateManager::beginDownload(const QUrl &url, qint64 expectedSize, const QString &sha256)
{
    m_manifest.size = expectedSize;
    m_manifest.sha256 = sha256;
    m_zipPath = m_updateDir + QStringLiteral("/") + QString::fromLatin1(kPackageAsset);
    QFile::remove(m_zipPath);
    QFile::remove(m_zipPath + QStringLiteral(".part"));
    QFile::remove(m_updateDir + QStringLiteral("/update-result.json"));
    QFile::remove(m_updateDir + QStringLiteral("/updater-ready.flag"));
    QFile::remove(m_updateDir + QStringLiteral("/updater-cancel.flag"));

    m_part.setFileName(m_zipPath + QStringLiteral(".part"));
    if (!m_part.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        fail(QStringLiteral("Não foi possível criar o ficheiro temporário da atualização."), true);
        return;
    }
    m_hash.reset();
    m_received = 0;
    m_total = -1;
    m_progressClock.start();
    setState(Downloading, QStringLiteral("A descarregar…"));
    setProgress(-1, QStringLiteral("A descarregar…"));

    QNetworkReply *reply = m_network.get(makeRequest(url, false));
    m_reply = reply;
    connect(reply, &QNetworkReply::readyRead, this, &UpdateManager::onDownloadReadyRead);
    connect(reply, &QNetworkReply::downloadProgress, this, [this](qint64, qint64 total) {
        // O total só vem dos cabeçalhos HTTP; sem ele a barra fica indeterminada (nunca inventamos %).
        m_total = total > 0 ? total : -1;
    });
    connect(reply, &QNetworkReply::finished, this, &UpdateManager::onDownloadFinished);
}

void UpdateManager::onDownloadReadyRead()
{
    if (!m_reply || m_state != Downloading) return;
    const int status = m_reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status != 0 && status != 200) return;     // corpo de erro/redirecionamento: tratado no fim
    const QByteArray chunk = m_reply->readAll();
    if (chunk.isEmpty()) return;
    if (m_received + chunk.size() > kMaxPackageBytes || m_received + chunk.size() > m_manifest.size) {
        abortDownload(QStringLiteral("O servidor enviou mais dados do que o esperado."));
        return;
    }
    if (m_part.write(chunk) != chunk.size()) {
        abortDownload(QStringLiteral("Não foi possível gravar a atualização (disco cheio ou sem permissão)."));
        return;
    }
    m_hash.addData(chunk);
    m_received += chunk.size();

    if (m_progressClock.elapsed() >= 100) {
        m_progressClock.restart();
        if (m_total > 0) {
            const double p = qBound(0.0, static_cast<double>(m_received) / static_cast<double>(m_total), 1.0);
            setProgress(p, QStringLiteral("A descarregar… %1%").arg(qRound(p * 100)));
        } else {
            setProgress(-1, QStringLiteral("A descarregar… %1").arg(formatBytes(m_received)));
        }
    }
}

void UpdateManager::abortDownload(const QString &message)
{
    if (m_reply) {
        m_reply->disconnect(this);
        m_reply->abort();
        m_reply->deleteLater();
        m_reply = nullptr;
    }
    m_part.close();
    QFile::remove(m_part.fileName());
    fail(message, true);
}

void UpdateManager::onDownloadFinished()
{
    QNetworkReply *reply = m_reply;
    if (!reply || m_state != Downloading) return;
    m_reply = nullptr;
    reply->deleteLater();

    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (reply->error() != QNetworkReply::NoError || status != 200) {
        m_part.close(); QFile::remove(m_part.fileName());
        fail(QStringLiteral("Download interrompido: %1 Podes tentar novamente.").arg(networkMessage(reply)), true);
        return;
    }
    const QByteArray rest = reply->readAll();
    if (!rest.isEmpty()) {
        if (m_received + rest.size() > m_manifest.size || m_part.write(rest) != rest.size()) {
            m_part.close(); QFile::remove(m_part.fileName());
            fail(QStringLiteral("Não foi possível gravar a atualização."), true);
            return;
        }
        m_hash.addData(rest);
        m_received += rest.size();
    }
    if (!m_part.flush()) { m_part.close(); QFile::remove(m_part.fileName()); fail(QStringLiteral("Falha ao gravar a atualização no disco."), true); return; }
    m_part.close();

    if (m_received != m_manifest.size) {
        QFile::remove(m_part.fileName());
        fail(QStringLiteral("Download incompleto (%1 de %2 bytes). Podes tentar novamente.").arg(m_received).arg(m_manifest.size), true);
        return;
    }
    const QString digest = QString::fromLatin1(m_hash.result().toHex());
    if (digest != m_manifest.sha256) {
        QFile::remove(m_part.fileName());
        fail(QStringLiteral("A soma SHA-256 do pacote não corresponde ao manifesto. Instalação bloqueada."), true);
        return;
    }
    QFile::remove(m_zipPath);
    if (!QFile::rename(m_part.fileName(), m_zipPath)) {
        fail(QStringLiteral("Não foi possível finalizar o ficheiro descarregado."), true);
        return;
    }
    setProgress(1.0, QStringLiteral("A verificar…"));
    verifyAndPrepare();
}

void UpdateManager::verifyAndPrepare()
{
    setState(Verifying, QStringLiteral("A verificar…"));
    auto *watcher = new QFutureWatcher<QString>(this);
    connect(watcher, &QFutureWatcher<QString>::finished, this, [this, watcher] {
        const QString err = watcher->result();
        watcher->deleteLater();
        if (!err.isEmpty()) {
            QFile::remove(m_zipPath);
            fail(QStringLiteral("O pacote foi bloqueado: %1").arg(err), true);
            return;
        }
        launchUpdater();
    });
    watcher->setFuture(QtConcurrent::run(validateZipFile, m_zipPath));
}

void UpdateManager::launchUpdater()
{
#ifdef Q_OS_WIN
    const QString appDir = QCoreApplication::applicationDirPath();
    const QString helper = appDir + QStringLiteral("/VYTRIXUpdater.exe");
    if (!QFileInfo::exists(helper)) { fail(QStringLiteral("O componente de atualização (VYTRIXUpdater.exe) não foi encontrado."), true); return; }

    bool writable = false;
    {
        QTemporaryFile probe(appDir + QStringLiteral("/.vytrix-write-test-XXXXXX"));
        writable = probe.open();
    }
    const bool elevate = !processIsElevated() && (!writable || vytrixServiceInstalled());

    const QStringList args = {
        QStringLiteral("--zip"), QDir::toNativeSeparators(m_zipPath),
        QStringLiteral("--sha256"), m_manifest.sha256,
        QStringLiteral("--size"), QString::number(m_manifest.size),
        QStringLiteral("--version"), m_release.versionText,
        QStringLiteral("--pid"), QString::number(QCoreApplication::applicationPid()),
        QStringLiteral("--log"), QDir::toNativeSeparators(m_updateDir + QStringLiteral("/updater.log")),
    };
    setState(Verifying, elevate ? QStringLiteral("A aguardar autorização do Windows…") : QStringLiteral("A preparar a instalação…"));
    auto *watcher = new QFutureWatcher<LaunchResult>(this);
    connect(watcher, &QFutureWatcher<LaunchResult>::finished, this, [this, watcher] {
        const LaunchResult r = watcher->result();
        watcher->deleteLater();
        if (!r.ok) { fail(r.error, true); return; }
        m_helperProcess = r.process;
        setState(Verifying, QStringLiteral("A preparar a instalação…"));
        m_readyClock.start();
        m_readyTimer.start();
    });
    watcher->setFuture(QtConcurrent::run(launchHelper, helper, args, elevate));
#else
    fail(QStringLiteral("A instalação automática só está disponível no Windows."), true);
#endif
}

void UpdateManager::pollUpdaterReady()
{
    if (QFile::exists(m_updateDir + QStringLiteral("/updater-ready.flag"))) {
        m_readyTimer.stop();
        setState(Installing, QStringLiteral("A instalar…"));
        setProgress(-1, QStringLiteral("A instalar…"));
        QTimer::singleShot(700, this, [this] { emit quitRequested(); });
        return;
    }
#ifdef Q_OS_WIN
    if (m_helperProcess && WaitForSingleObject(reinterpret_cast<HANDLE>(m_helperProcess), 0) == WAIT_OBJECT_0) {
        // O instalador terminou sem sinalizar: ler o motivo.
        m_readyTimer.stop();
        CloseHandle(reinterpret_cast<HANDLE>(m_helperProcess));
        m_helperProcess = 0;
        QString reason = QStringLiteral("O instalador da atualização terminou inesperadamente.");
        QFile f(m_updateDir + QStringLiteral("/update-result.json"));
        if (f.open(QIODevice::ReadOnly)) {
            const QString e = QJsonDocument::fromJson(f.readAll()).object().value(QStringLiteral("error")).toString();
            if (!e.isEmpty()) reason = e;
            f.close(); f.remove();
        }
        QFile::remove(m_zipPath);
        fail(reason, true);
        return;
    }
#endif
    if (m_readyClock.elapsed() > 45000) {
        m_readyTimer.stop();
        QFile cancel(m_updateDir + QStringLiteral("/updater-cancel.flag"));
        if (cancel.open(QIODevice::WriteOnly)) cancel.write("1");
        fail(QStringLiteral("O instalador da atualização não respondeu. Podes tentar novamente."), true);
    }
}

void UpdateManager::applyPreviousResult()
{
    QFile f(m_updateDir + QStringLiteral("/update-result.json"));
    if (!f.open(QIODevice::ReadOnly)) {
        QFile::remove(m_updateDir + QStringLiteral("/") + QString::fromLatin1(kPackageAsset) + QStringLiteral(".part"));
        return;
    }
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    f.close();
    f.remove();
    QFile::remove(m_updateDir + QStringLiteral("/updater-ready.flag"));
    QFile::remove(m_updateDir + QStringLiteral("/updater-cancel.flag"));
    const QString version = o.value(QStringLiteral("version")).toString();
    if (o.value(QStringLiteral("ok")).toBool()) {
        QFile::remove(m_updateDir + QStringLiteral("/") + QString::fromLatin1(kPackageAsset));
        emit notice(QStringLiteral("success"), QStringLiteral("VYTRIX atualizado"),
                    QStringLiteral("Estás agora na versão v%1.").arg(version));
    } else {
        const QString msg = o.value(QStringLiteral("error")).toString();
        const bool rolled = o.value(QStringLiteral("rolledBack")).toBool();
        emit notice(QStringLiteral("error"), QStringLiteral("A atualização não foi instalada"),
                    (rolled ? QStringLiteral("Foi reposta a versão anterior. ") : QString()) + msg);
    }
}
