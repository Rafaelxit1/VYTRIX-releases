#include "MaintenanceManager.h"

#include "Gaming/GameAgentManager.h"
#include "Network/NetworkManager.h"
#include "StartupManager.h"
#include "System/SystemOperations.h"
#include "Tweaks/TweakModel.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QTimer>
#include <QStringList>

MaintenanceManager::MaintenanceManager(NetworkManager *network, SystemOperations *system,
                                       TweakModel *tweaks, GameAgentManager *gameAgent,
                                       StartupManager *startup, QObject *parent)
    : QObject(parent), m_network(network), m_system(system), m_tweaks(tweaks),
      m_gameAgent(gameAgent), m_startup(startup)
{
}

void MaintenanceManager::setStatus(const QString &status)
{
    if (m_status == status) return;
    m_status = status;
    emit statusChanged();
}

bool MaintenanceManager::restoreAllForUninstall(QString *error)
{
    if (m_restoring) {
        if (error) *error = QStringLiteral("Já existe uma operação de restauro em curso.");
        return false;
    }
    m_restoring = true;
    emit restoringChanged();
    QStringList failures;
    QString localError;

    // Cada subsistema é tentado mesmo que outro falhe. A desinstalação só prossegue
    // quando todos os snapshots locais foram confirmados como restaurados.
    if (m_gameAgent && !m_gameAgent->restoreAllManagedChanges(&localError))
        failures << QStringLiteral("Game Agent: %1").arg(localError);
    localError.clear();
    if (m_network && !m_network->restoreAllManagedChanges(&localError))
        failures << QStringLiteral("Rede: %1").arg(localError);
    localError.clear();
    if (m_system && !m_system->restoreAllManagedChanges(&localError))
        failures << QStringLiteral("Sistema: %1").arg(localError);
    localError.clear();
    if (m_tweaks && !m_tweaks->restoreAllManagedChanges(&localError))
        failures << QStringLiteral("Optimizações: %1").arg(localError);
    localError.clear();
    if (m_startup && !m_startup->restoreAllManagedChanges(&localError))
        failures << QStringLiteral("Arranque: %1").arg(localError);

    m_restoring = false;
    emit restoringChanged();
    if (!failures.isEmpty()) {
        const QString message = QStringLiteral("A desinstalação foi bloqueada porque nem todas as alterações puderam ser restauradas:\n%1\n\nOs snapshots pendentes foram mantidos.")
            .arg(failures.join(QStringLiteral("\n")));
        setStatus(message);
        if (error) *error = message;
        emit operationFinished(false, QStringLiteral("Restauro de manutenção"), message);
        return false;
    }

    const QString message = QStringLiteral("As alterações locais do VYTRIX foram restauradas. O serviço SYSTEM será verificado e removido pelo instalador, através do seu próprio mecanismo de Recovery.");
    setStatus(message);
    if (error) error->clear();
    emit operationFinished(true, QStringLiteral("Restauro concluído"), message);
    return true;
}

bool MaintenanceManager::prepareAndLaunchUninstaller()
{
    // O Inno Setup é o responsável por elevar o processo e chamar --prepare-uninstall.
    // Não tentamos restaurar snapshots privilegiados a partir da sessão normal da UI.
    const QString uninstaller = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("unins000.exe"));
    if (!QFileInfo::exists(uninstaller)) {
        const QString message = QStringLiteral("O desinstalador do VYTRIX não foi encontrado nesta instalação. Nenhum ficheiro foi removido.");
        setStatus(message);
        emit operationFinished(false, QStringLiteral("Desinstalador indisponível"), message);
        return false;
    }
    if (!QProcess::startDetached(uninstaller, {}, QCoreApplication::applicationDirPath())) {
        const QString message = QStringLiteral("Não foi possível iniciar o desinstalador. A aplicação permanece instalada e nenhuma alteração foi removida.");
        setStatus(message);
        emit operationFinished(false, QStringLiteral("Falha ao iniciar desinstalador"), message);
        return false;
    }
    setStatus(QStringLiteral("Desinstalador iniciado. O VYTRIX vai fechar para libertar os ficheiros da instalação."));
    QTimer::singleShot(1200, QCoreApplication::instance(), [] { QCoreApplication::quit(); });
    return true;
}
