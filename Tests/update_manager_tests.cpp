// Testes de integração do UpdateManager contra um servidor HTTP local (python), compilado com
// -DVYTRIX_UPDATE_TESTING. Cobre verificação, download, progresso, SHA-256 e pacotes inválidos.
#include "Update/UpdateManager.h"
#include "Update/Sha256.h"
#include "miniz.h"

#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QSettings>
#include <QCryptographicHash>
#include <functional>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTimer>
#include <cstdio>

static int checks = 0, failures = 0;
static void check(bool ok, const QString &label)
{
    ++checks;
    if (!ok) { ++failures; std::printf("FALHOU: %s\n", qPrintable(label)); }
}

class UpdateManagerTestAccess
{
public:
    static void download(UpdateManager &m, const QUrl &u, qint64 size, const QString &sha)
    {
        m.m_state = UpdateManager::Available;
        m.m_lock = nullptr;
        m.beginDownload(u, size, sha);
    }
};

static QByteArray fakePe()
{
    QByteArray d(0x140, 0);
    d[0] = 'M'; d[1] = 'Z'; d[0x3c] = char(0x80); d[0x80] = 'P'; d[0x81] = 'E'; d[0x84] = char(0x64); d[0x85] = char(0x86);
    return d;
}

static QByteArray makeZip(bool complete)
{
    mz_zip_archive z{}; mz_zip_zero_struct(&z); mz_zip_writer_init_heap(&z, 0, 0);
    const QByteArray pe = fakePe();
    QStringList names = {"VYTRIX.exe", "VytrixService.exe", "VytrixRecovery.exe", "VYTRIXUpdater.exe", "Qt6Core.dll"};
    if (!complete) names.removeLast();
    for (const auto &n : names) mz_zip_writer_add_mem(&z, n.toUtf8().constData(), pe.constData(), size_t(pe.size()), MZ_DEFAULT_LEVEL);
    QByteArray big(300000, 'x');
    mz_zip_writer_add_mem(&z, "data/big.bin", big.constData(), size_t(big.size()), MZ_NO_COMPRESSION);
    void *buf = nullptr; size_t size = 0;
    mz_zip_writer_finalize_heap_archive(&z, &buf, &size);
    QByteArray out(static_cast<const char *>(buf), int(size));
    mz_zip_writer_end(&z); mz_free(buf);
    return out;
}

static bool waitFor(UpdateManager &m, std::function<bool()> done, int ms = 15000)
{
    QEventLoop loop; QTimer t; t.setSingleShot(true);
    QObject::connect(&t, &QTimer::timeout, &loop, &QEventLoop::quit);
    QTimer poll; QObject::connect(&poll, &QTimer::timeout, &loop, [&] { if (done()) loop.quit(); });
    poll.start(20); t.start(ms);
    if (!done()) loop.exec();
    return done();
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName("VYTRIXTest");
    QCoreApplication::setApplicationName("VYTRIXTest");
    QCoreApplication::setApplicationVersion("0.2.0");
    const QString port = argc > 1 ? argv[1] : "18765";
    const QString host = "127.0.0.1:" + port;
    qputenv("VYTRIX_UPDATE_TEST_HOST", host.toUtf8());
    QSettings().remove("update/betaChannel");

    const QByteArray good = makeZip(true), incomplete = makeZip(false);
    const QString goodSha = QString::fromLatin1(QCryptographicHash::hash(good, QCryptographicHash::Sha256).toHex());
    const QString badSha(64, QLatin1Char('a'));

    { QFile f("/tmp/vytrix_update_pkg_good.zip"); f.open(QIODevice::WriteOnly | QIODevice::Truncate); f.write(good); }
    { QFile f("/tmp/vytrix_update_pkg_incomplete.zip"); f.open(QIODevice::WriteOnly | QIODevice::Truncate); f.write(incomplete); }
    QTemporaryDir dir;
    auto release = [&](const QString &tag, bool pre, bool withAssets) {
        QJsonObject o{{"tag_name", tag}, {"prerelease", pre}, {"draft", false}, {"body", "notas"}};
        QJsonArray assets;
        if (withAssets) {
            const QString base = "http://" + host + "/Rafaelxit1/VYTRIX-releases/releases/download/" + tag + "/";
            assets.append(QJsonObject{{"name", "VYTRIX-win-x64.zip"}, {"browser_download_url", base + "VYTRIX-win-x64.zip"}, {"size", good.size()}, {"state", "uploaded"}});
            assets.append(QJsonObject{{"name", "release-manifest.json"}, {"browser_download_url", base + "release-manifest.json"}, {"size", 300}, {"state", "uploaded"}});
        }
        o["assets"] = assets;
        return o;
    };
    // Os cenários são escolhidos pelo servidor com base num ficheiro de controlo.
    auto setScenario = [&](const QString &name) { QFile f(QDir::tempPath() + "/vytrix_update_scenario"); f.open(QIODevice::WriteOnly | QIODevice::Truncate); f.write(name.toUtf8()); };
    Q_UNUSED(release); Q_UNUSED(dir); Q_UNUSED(badSha); Q_UNUSED(incomplete); Q_UNUSED(goodSha); Q_UNUSED(setScenario);

    // O servidor (tests/update_server.py) fornece os cenários; ver run_update_tests.sh.
    check(QString::fromLatin1(vytrix::update::kRepoOwner) == "Rafaelxit1"
              && QString::fromLatin1(vytrix::update::kRepoName) == "VYTRIX-releases",
          "atualizador aponta para Rafaelxit1/VYTRIX-releases");

    QTemporaryDir data;
    UpdateManager m(data.path());
    qputenv("VYTRIX_UPDATE_TEST_API", ("http://" + host + "/api").toUtf8());
    UpdateManagerTestAccess a;

    QByteArray ok = good;
    // 1. Atualizado
    setScenario("uptodate");
    m.checkForUpdates();
    check(waitFor(m, [&] { return m.state() != UpdateManager::Checking; }) && m.state() == UpdateManager::UpToDate && !m.updateAvailable(), "versão igual: sem botão Update");
    // 2. Mais recente
    setScenario("newer");
    m.checkForUpdates();
    check(waitFor(m, [&] { return m.state() != UpdateManager::Checking; }) && m.state() == UpdateManager::Available, "release mais recente: Available");
    check(m.buttonText() == "Update · v0.3.0" && m.latestVersion() == "0.3.0", "texto do botão");
    // 3. Só pré-lançamento mais recente
    setScenario("prerelease");
    m.checkForUpdates();
    check(waitFor(m, [&] { return m.state() != UpdateManager::Checking; }) && m.state() == UpdateManager::UpToDate, "só pre-release: canal estável ignora");
    m.setBetaChannel(true);
    check(waitFor(m, [&] { return m.state() != UpdateManager::Checking; }) && m.state() == UpdateManager::Available, "canal beta aceita pre-release");
    m.setBetaChannel(false);
    waitFor(m, [&] { return m.state() != UpdateManager::Checking; });
    // 4. Sem assets / manifesto inválido
    setScenario("noassets");
    m.checkForUpdates();
    check(waitFor(m, [&] { return m.state() != UpdateManager::Checking; }) && !m.updateAvailable(), "sem pacote anexado: não oferece");
    setScenario("badmanifest");
    m.checkForUpdates();
    check(waitFor(m, [&] { return m.state() != UpdateManager::Checking; }) && !m.updateAvailable(), "manifesto incoerente: não oferece");
    // 4b. Sem releases vs repositório privado (ambos devolvem 404 em /releases/latest)
    setScenario("noreleases");
    m.checkForUpdates();
    check(waitFor(m, [&] { return m.state() != UpdateManager::Checking; }) && m.state() == UpdateManager::UpToDate
              && m.statusText().contains("não há versões"),
          "repositório acessível sem releases: ainda não há versões");
    setScenario("private");
    m.checkForUpdates();
    check(waitFor(m, [&] { return m.state() != UpdateManager::Checking; }) && m.state() == UpdateManager::Idle
              && m.statusText().contains("privado") && !m.updateAvailable(),
          "repositório privado: 404 não é tratado como 'sem versões'");

    // 5. Sem ligação
    qputenv("VYTRIX_UPDATE_TEST_API", "http://127.0.0.1:1/api");
    m.checkForUpdates();
    check(waitFor(m, [&] { return m.state() != UpdateManager::Checking; }) && m.state() == UpdateManager::Idle && !m.statusText().isEmpty(), "sem ligação: falha discreta, sem crash");
    qputenv("VYTRIX_UPDATE_TEST_API", ("http://" + host + "/api").toUtf8());

    // 6. Downloads (fluxo completo até à entrega ao instalador, que no Linux falha de forma controlada)
    auto runDownload = [&](const QString &path, qint64 size, const QString &sha, QList<double> *progress = nullptr) {
        if (progress) QObject::connect(&m, &UpdateManager::progressChanged, [&m, progress] { progress->append(m.progress()); });
        UpdateManagerTestAccess::download(m, QUrl("http://" + host + path), size, sha);
        waitFor(m, [&] { return m.state() == UpdateManager::Failed || m.state() == UpdateManager::Installing; }, 20000);
    };
    runDownload("/pkg/good.zip", good.size(), goodSha);
    check(m.state() == UpdateManager::Failed && m.errorText().contains("Windows"), "pacote válido percorre todo o fluxo até ao instalador: " + m.errorText());
    check(QFile::exists(data.path() + "/Update/VYTRIX-win-x64.zip"), "pacote guardado e verificado");
    m.dismissError();

    runDownload("/pkg/good.zip", good.size(), badSha);
    check(m.state() == UpdateManager::Failed && m.errorText().contains("SHA-256"), "SHA-256 diferente bloqueia");
    check(!QFile::exists(data.path() + "/Update/VYTRIX-win-x64.zip"), "pacote com SHA errado não fica no disco");
    m.dismissError();

    runDownload("/pkg/truncated.zip", good.size(), goodSha);
    check(m.state() == UpdateManager::Failed && (m.errorText().contains("incompleto") || m.errorText().contains("interrompido")), "download interrompido tratado: " + m.errorText());
    check(!QFile::exists(data.path() + "/Update/VYTRIX-win-x64.zip.part"), "sem .part após interrupção");
    m.dismissError();
    check(m.state() == UpdateManager::Available || m.state() == UpdateManager::Idle, "após erro volta a poder tentar");

    QList<double> prog;
    runDownload("/pkg/nolength.zip", good.size(), goodSha, &prog);
    bool allIndeterminate = !prog.isEmpty();
    for (double p : prog) if (p >= 0 && p < 1.0) allIndeterminate = false;
    check(allIndeterminate, "sem Content-Length: progresso indeterminado (sem % inventada)");
    m.dismissError();

    QList<double> prog2;
    runDownload("/pkg/slow.zip", good.size(), goodSha, &prog2);
    bool sawFraction = false;
    for (double p : prog2) if (p > 0 && p < 1) sawFraction = true;
    check(sawFraction, "com Content-Length: progresso real entre 0 e 1");
    m.dismissError();

    runDownload("/pkg/incomplete.zip", incomplete.size(), QString::fromLatin1(QCryptographicHash::hash(incomplete, QCryptographicHash::Sha256).toHex()));
    check(m.state() == UpdateManager::Failed && m.errorText().contains("bloqueado"), "pacote incompleto (ficheiro essencial em falta) bloqueado: " + m.errorText());
    check(!QFile::exists(data.path() + "/Update/VYTRIX-win-x64.zip"), "pacote inválido apagado");
    m.dismissError();

    runDownload("/pkg/notzip.zip", 1000, QString::fromLatin1(QCryptographicHash::hash(QByteArray(1000, 'q'), QCryptographicHash::Sha256).toHex()));
    check(m.state() == UpdateManager::Failed && m.errorText().contains("bloqueado"), "ficheiro que não é zip bloqueado");
    m.dismissError();

    runDownload("/pkg/missing.zip", 1000, goodSha);
    check(m.state() == UpdateManager::Failed, "HTTP 404 no download tratado");
    m.dismissError();

    // 7. Segundo clique em Update durante o download: só um download
    setScenario("newer");
    m.checkForUpdates();
    waitFor(m, [&] { return m.state() == UpdateManager::Available; });
    int started = 0;
    QObject::connect(&m, &UpdateManager::stateChanged, [&] { if (m.state() == UpdateManager::Downloading) ++started; });
    m.startUpdate();
    m.startUpdate();
    m.startUpdate();
    waitFor(m, [&] { return m.state() == UpdateManager::Failed; }, 20000);
    check(started == 1, QString("três cliques seguidos iniciam um único download (iniciados: %1)").arg(started));

    std::printf("%d verificacoes, %d falhas\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
