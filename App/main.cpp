#include <QApplication>
#include <QStringList>
#include <QFont>
#include <QIcon>
#include <QMessageBox>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQmlError>
#include <QStandardPaths>
#include <QThread>
#include <QTimer>

#include "CatalogLoader.h"
#include "Performance/TelemetryManager.h"
#include "Gaming/GameAgentManager.h"
#include "CompositeRegistry.h"
#include "HardwareProbe.h"
#include "NvDrsRegistry.h"
#include "JsonStateStore.h"
#include "Logger.h"
#include "NetworkManager.h"
#include "Net/ConnectionsManager.h"
#include "Net/DnsLab.h"
#include "Route/RouteEngine.h"
#include "Memory/MemoryManager.h"
#include "TweakEngine.h"
#include "TweakModel.h"
#include "WinRegistry.h"
#include "System/SingleInstance.h"
#include "System/ServiceClient.h"
#include "System/ServiceOptimizer.h"
#include "Maintenance/MaintenanceManager.h"
#include "Maintenance/StartupManager.h"
#include "Maintenance/SystemCleanerManager.h"
#include "System/Elevation.h"
#include "System/SystemOperations.h"
#include "System/TrayController.h"
#include "VytrixCore.h"
#include "Update/UpdateManager.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setOrganizationName(QStringLiteral("VYTRIX"));
    QApplication::setApplicationName(QStringLiteral("VYTRIX"));
    QApplication::setApplicationVersion(QStringLiteral(VYTRIX_VERSION));
    QApplication::setFont(QFont(QStringLiteral("Segoe UI Variable Text"), 10));
    // O VYTRIX só fecha quando o QML pede (Qt.quit) ou pelo menu da bandeja.
    QApplication::setQuitOnLastWindowClosed(false);

    const QIcon appIcon(QStringLiteral(":/Assets/Images/vytrix.png"));
    QApplication::setWindowIcon(appIcon);

    // A preparação de desinstalação é uma execução one-shot iniciada pelo instalador.
    // Não pode activar a instância interactiva nem abrir o servidor de instância única.
    const bool prepareUninstall = app.arguments().contains(QStringLiteral("--prepare-uninstall"));
    SingleInstance instance;
    if (prepareUninstall) {
        if (instance.requestQuitExisting()) QThread::msleep(1500);
        if (instance.otherInstanceRunning()) {
            qCritical() << "A instância interactiva do VYTRIX continua aberta. Fecha-a e volta a executar o desinstalador.";
            return 22;
        }
    } else {
        if (app.arguments().contains(QStringLiteral("--elevated"))) {
            for (int i = 0; i < 25 && instance.activateExisting(); ++i)
                QThread::msleep(200);
        }
        if (instance.activateExisting()) return 0;
        instance.listen();
    }

    Logger::init();

    VytrixCore core;
    UpdateManager updateManager(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation));
    QObject::connect(&updateManager, &UpdateManager::notice, &core,
                     [&core](const QString &type, const QString &title, const QString &message) {
                         core.notifications()->post(type, title, message);
                     });
    // O VYTRIXUpdater.exe espera que a aplicação termine; fechamos de forma ordenada (sem forçar nada).
    QObject::connect(&updateManager, &UpdateManager::quitRequested, &core, &VytrixCore::quit);
    ServiceClient serviceClient;
    SystemOperations systemOperations(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)
                                      + QStringLiteral("/system-operations.json"), &serviceClient);
    ServiceOptimizer serviceOptimizer(&serviceClient, &systemOperations);
    NetworkManager networkManager(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)
                                  + QStringLiteral("/network-state.json"));
    // Spec 01: benchmark DNS multi-resolver, monitor de rede, Connections e RAM Cleaner.
    const QString netDataDir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    DnsLab dnsLab;
    ConnectionsManager connections(&networkManager, netDataDir);
    RouteEngine routeEngine(netDataDir);
    MemoryManager memoryManager;
    TelemetryManager telemetryManager;
    GameAgentManager gameAgent(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)
                               + QStringLiteral("/game-agent-state.json"), &systemOperations);
    const QString appDataPath = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    StartupManager startupManager(appDataPath + QStringLiteral("/startup-state.json"));
    QObject::connect(&networkManager, &NetworkManager::operationFinished, &core,
                     [&core](bool success, const QString &title, const QString &message) {
                         core.notifications()->post(success ? QStringLiteral("success") : QStringLiteral("error"),
                                                    title, message);
                     });
    QObject::connect(&dnsLab, &DnsLab::operationFinished, &core,
                     [&core](bool success, const QString &title, const QString &message) {
                         core.notifications()->post(success ? QStringLiteral("success") : QStringLiteral("error"),
                                                    title, message);
                     });
    QObject::connect(&routeEngine, &RouteEngine::operationFinished, &core,
                     [&core](bool success, const QString &title, const QString &message) {
                         core.notifications()->post(success ? QStringLiteral("success") : QStringLiteral("error"),
                                                    title, message);
                     });
    QObject::connect(&connections, &ConnectionsManager::operationFinished, &core,
                     [&core](bool success, const QString &title, const QString &message) {
                         core.notifications()->post(success ? QStringLiteral("success") : QStringLiteral("error"),
                                                    title, message);
                     });
    QObject::connect(&memoryManager, &MemoryManager::operationFinished, &core,
                     [&core](bool success, const QString &title, const QString &message) {
                         core.notifications()->post(success ? QStringLiteral("success") : QStringLiteral("error"),
                                                    title, message);
                     });
    QObject::connect(&gameAgent, &GameAgentManager::stateChanged, &memoryManager, [&] {
        memoryManager.notifyGamesRunning(gameAgent.runningCount());
        QStringList running;
        for (const QVariant &item : gameAgent.runningGames())
            running << item.toMap().value(QStringLiteral("imageName")).toString();
        networkManager.syncGameTrafficTargets(running);
    });
    QObject::connect(&systemOperations, &SystemOperations::operationFinished, &core,
                     [&core](bool success, const QString &title, const QString &message) {
                         core.notifications()->post(success ? QStringLiteral("success") : QStringLiteral("error"),
                                                    title, message);
                     });
    QObject::connect(&serviceOptimizer, &ServiceOptimizer::operationFinished, &core,
                     [&core](bool success, const QString &title, const QString &message) {
                         core.notifications()->post(success ? QStringLiteral("success") : QStringLiteral("error"),
                                                    title, message);
                     });
    QObject::connect(&gameAgent, &GameAgentManager::operationFinished, &core,
                     [&core](bool success, const QString &title, const QString &message) {
                         core.notifications()->post(success ? QStringLiteral("success") : QStringLiteral("error"),
                                                    title, message);
                     });
    QObject::connect(&serviceClient, &ServiceClient::operationFinished, &core,
                     [&core](bool success, const QString &title, const QString &message) {
                         core.notifications()->post(success ? QStringLiteral("success") : QStringLiteral("error"),
                                                    title, message);
                     });
    core.setStartHidden(app.arguments().contains(QStringLiteral("--tray")));

    // Fase 03: motor de tweaks reais (registo do Windows), com snapshot, verificação e reversão.
    WinRegistry winRegistry;
    NvDrsRegistry nvRegistry;
    CompositeRegistry registry(winRegistry, nvRegistry);
    const vx::HwProfile hw = HardwareProbe::probe();
    JsonStateStore store(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)
                         + QStringLiteral("/state.json"));
    vx::TweakEngine tweakEngine(registry, store);
    QString catalogError;
    tweakEngine.setCatalog(CatalogLoader::load(QStringLiteral(":/Catalog/tweaks.json"), &catalogError));
    if (!catalogError.isEmpty())
        qWarning().noquote() << catalogError;

    TweakModel tweaks(tweakEngine, registry, store, core.notifications(), core.settings(), hw);
    MaintenanceManager maintenanceManager(&networkManager, &systemOperations, &tweaks,
                                          &gameAgent, &startupManager);
    if (prepareUninstall) {
        if (!Elevation::isAdmin()) {
            qCritical() << "A preparação de desinstalação tem de ser executada com permissões de administrador.";
            return 21;
        }
        QString restoreError;
        if (!maintenanceManager.restoreAllForUninstall(&restoreError)) {
            qCritical().noquote() << restoreError;
            return 20;
        }
        return 0;
    }
    SystemCleanerManager cleanerManager;
    QObject::connect(&cleanerManager, &SystemCleanerManager::operationFinished, &core,
                     [&core](bool success, const QString &title, const QString &message) {
                         core.notifications()->post(success ? QStringLiteral("success") : QStringLiteral("warning"), title, message);
                     });
    QObject::connect(&maintenanceManager, &MaintenanceManager::operationFinished, &core,
                     [&core](bool success, const QString &title, const QString &message) {
                         core.notifications()->post(success ? QStringLiteral("success") : QStringLiteral("error"), title, message);
                     });
    QObject::connect(&startupManager, &StartupManager::operationFinished, &core,
                     [&core](bool success, const QString &title, const QString &message) {
                         core.notifications()->post(success ? QStringLiteral("success") : QStringLiteral("warning"), title, message);
                     });
    TweakFilterModel tweakView;       // página Optimizations (filtra por categoria)
    tweakView.setSourceModel(&tweaks);
    TweakFilterModel restoreView;     // Restore Center (só os ativos)
    restoreView.setSourceModel(&tweaks);
    restoreView.setOnlyActive(true);

    // Modo seguro: esconde os tweaks Expert (os já ativos continuam visíveis para poderem ser revertidos).
    tweakView.setHideExpert(core.settings()->safeMode());
    QObject::connect(core.settings(), &AppSettings::safeModeChanged, &tweakView,
                     [&] { tweakView.setHideExpert(core.settings()->safeMode()); });

    TrayController tray(QIcon(QStringLiteral(":/Assets/Icons/vytrix-tray.png")));
    QObject::connect(&tray, &TrayController::quitRequested, &core, &VytrixCore::quit);
    QObject::connect(&instance, &SingleInstance::quitRequested, &core, &VytrixCore::quit);
    // Segunda execução do .exe -> mostra a janela da primeira.
    QObject::connect(&instance, &SingleInstance::showRequested, &tray, &TrayController::showRequested);

    QQmlApplicationEngine engine;
    QStringList qmlErrors;
    QObject::connect(&engine, &QQmlEngine::warnings, &engine, [&qmlErrors](const QList<QQmlError> &list) {
        for (const QQmlError &e : list) {
            qWarning().noquote() << e.toString();
            if (qmlErrors.size() < 12)
                qmlErrors << e.toString();
        }
    });

    QQmlContext *ctx = engine.rootContext();
    ctx->setContextProperty(QStringLiteral("core"), &core);
    ctx->setContextProperty(QStringLiteral("updateManager"), &updateManager);
    // Verificação discreta ao arrancar (em segundo plano; uma falha de rede nunca incomoda).
    QTimer::singleShot(4000, &updateManager, &UpdateManager::checkInBackground);
    ctx->setContextProperty(QStringLiteral("appSettings"), core.settings());
    ctx->setContextProperty(QStringLiteral("notifications"), core.notifications());
    ctx->setContextProperty(QStringLiteral("optimizations"), core.optimizations());
    ctx->setContextProperty(QStringLiteral("windowEffects"), core.windowEffects());
    ctx->setContextProperty(QStringLiteral("tray"), &tray);
    ctx->setContextProperty(QStringLiteral("tweaks"), &tweaks);
    ctx->setContextProperty(QStringLiteral("tweakView"), &tweakView);
    ctx->setContextProperty(QStringLiteral("restoreView"), &restoreView);
    ctx->setContextProperty(QStringLiteral("systemOperations"), &systemOperations);
    ctx->setContextProperty(QStringLiteral("serviceClient"), &serviceClient);
    ctx->setContextProperty(QStringLiteral("serviceOptimizer"), &serviceOptimizer);
    ctx->setContextProperty(QStringLiteral("networkManager"), &networkManager);
    ctx->setContextProperty(QStringLiteral("dnsLab"), &dnsLab);
    ctx->setContextProperty(QStringLiteral("connections"), &connections);
    ctx->setContextProperty(QStringLiteral("routeEngine"), &routeEngine);
    ctx->setContextProperty(QStringLiteral("memoryManager"), &memoryManager);
    ctx->setContextProperty(QStringLiteral("telemetry"), &telemetryManager);
    ctx->setContextProperty(QStringLiteral("gameAgent"), &gameAgent);
    ctx->setContextProperty(QStringLiteral("cleanerManager"), &cleanerManager);
    ctx->setContextProperty(QStringLiteral("startupManager"), &startupManager);
    ctx->setContextProperty(QStringLiteral("maintenanceManager"), &maintenanceManager);

    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [&qmlErrors] {
                         const QString details = qmlErrors.isEmpty()
                             ? QStringLiteral("(sem detalhes)")
                             : qmlErrors.join(QLatin1Char('\n'));
                         qCritical().noquote() << "Falha ao criar a interface:\n" << details;
                         QMessageBox::critical(nullptr, QStringLiteral("VYTRIX"),
                             QStringLiteral("Não foi possível iniciar a interface.\n\n%1\n\nLog: %2")
                                 .arg(details, Logger::logFilePath()));
                         QCoreApplication::exit(-1);
                     },
                     Qt::QueuedConnection);

    engine.loadFromModule("Vytrix.UI", "Main");
    if (!engine.rootObjects().isEmpty()) {
        // O serviço valida o arranque também por WTS_SESSION_LOGON; este heartbeat
        // confirma adicionalmente que a interface do VYTRIX conseguiu iniciar.
        QTimer::singleShot(30000, &serviceClient, [&serviceClient] { serviceClient.markBootHealthy(); });
    }

    return app.exec();
}
