#include "ServiceClient.h"

#include "Service/ServicePolicy.h"

#include <algorithm>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QDateTime>
#include <QTimer>
#include <QStringList>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winsvc.h>
#include <shellapi.h>
#endif

#ifdef _WIN32
namespace {
bool pipeTransfer(HANDLE pipe, bool write, void *buffer, DWORD bytes, DWORD timeoutMs)
{
    OVERLAPPED operation{};
    operation.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!operation.hEvent) return false;

    DWORD transferred = 0;
    const BOOL immediate = write
        ? WriteFile(pipe, buffer, bytes, &transferred, &operation)
        : ReadFile(pipe, buffer, bytes, &transferred, &operation);
    bool success = false;
    if (immediate == TRUE) {
        success = GetOverlappedResult(pipe, &operation, &transferred, FALSE) == TRUE;
    } else if (GetLastError() == ERROR_IO_PENDING) {
        const DWORD wait = WaitForSingleObject(operation.hEvent, timeoutMs);
        if (wait == WAIT_OBJECT_0) {
            success = GetOverlappedResult(pipe, &operation, &transferred, FALSE) == TRUE;
        } else {
            CancelIoEx(pipe, &operation);
            WaitForSingleObject(operation.hEvent, INFINITE);
            DWORD ignored = 0;
            GetOverlappedResult(pipe, &operation, &ignored, FALSE);
            success = false;
        }
    }
    CloseHandle(operation.hEvent);
    return success && transferred == bytes;
}

QString configuredServiceExecutable()
{
    SC_HANDLE manager = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (!manager) return {};
    SC_HANDLE service = OpenServiceW(manager, vytrix::service::kServiceName, SERVICE_QUERY_CONFIG);
    if (!service) { CloseServiceHandle(manager); return {}; }
    DWORD required = 0;
    QueryServiceConfigW(service, nullptr, 0, &required);
    if (GetLastError() != ERROR_INSUFFICIENT_BUFFER || required == 0) {
        CloseServiceHandle(service); CloseServiceHandle(manager); return {};
    }
    std::vector<unsigned char> buffer(required);
    auto *config = reinterpret_cast<QUERY_SERVICE_CONFIGW *>(buffer.data());
    const bool queried = QueryServiceConfigW(service, config, required, &required) == TRUE;
    QString result;
    if (queried && config->lpBinaryPathName) {
        std::wstring command(config->lpBinaryPathName);
        std::wstring path;
        if (!command.empty() && command.front() == L'\"') {
            const std::size_t end = command.find(L'\"', 1);
            if (end != std::wstring::npos) path = command.substr(1, end - 1);
        } else {
            const std::size_t end = command.find(L".exe");
            if (end != std::wstring::npos) path = command.substr(0, end + 4);
        }
        if (!path.empty()) result = QString::fromStdWString(path);
    }
    CloseServiceHandle(service);
    CloseServiceHandle(manager);
    return result;
}
}
#endif

ServiceClient::ServiceClient(QObject *parent) : QObject(parent)
{
    const QDir applicationDirectory(QCoreApplication::applicationDirPath());
    m_installAvailable = QFileInfo::exists(applicationDirectory.filePath(QStringLiteral("VytrixService.exe"))) &&
                         QFileInfo::exists(applicationDirectory.filePath(QStringLiteral("VytrixRecovery.exe")));
    if (!m_installAvailable) {
        const QString installedService = configuredServiceExecutable();
        const QString recovery = installedService.isEmpty() ? QString{} :
            QFileInfo(installedService).absoluteDir().filePath(QStringLiteral("VytrixRecovery.exe"));
        m_installAvailable = !installedService.isEmpty() && QFileInfo::exists(installedService) &&
                             QFileInfo::exists(recovery);
    }
    connect(&m_refreshTimer, &QTimer::timeout, this, &ServiceClient::refresh);
    m_refreshTimer.setInterval(10000);
    m_refreshTimer.start();
    refresh();
}

bool ServiceClient::send(vytrix::service::Action action, std::uint32_t resourceId,
                         std::uint32_t value, vytrix::service::Response *response,
                         QString *error, const QString &serviceName) const
{
#ifdef _WIN32
    using namespace vytrix::service;
    Request request{};
    request.action = static_cast<std::uint32_t>(action);
    request.resourceId = resourceId;
    request.value = value;
    request.requestId = static_cast<std::uint64_t>(QDateTime::currentMSecsSinceEpoch());
    if (!serviceName.isEmpty()) {
        const std::u16string wide = serviceName.toStdU16String();
        if (wide.size() > kMaxServiceName) {
            if (error) *error = QStringLiteral("Nome de serviço demasiado longo.");
            return false;
        }
        std::copy(wide.begin(), wide.end(), request.serviceName);
    }
    if (!validate(request)) {
        if (error) *error = QStringLiteral("Pedido recusado pela política local do VYTRIX.");
        return false;
    }

    if (!WaitNamedPipeW(kPipeName, 250)) {
        if (error) *error = QStringLiteral("O serviço VYTRIX não está disponível. Instala-o ou verifica o estado do serviço.");
        return false;
    }
    HANDLE pipe = CreateFileW(kPipeName, GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                              OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
    if (pipe == INVALID_HANDLE_VALUE) {
        if (error) *error = QStringLiteral("Não foi possível ligar ao serviço VYTRIX (erro %1).").arg(GetLastError());
        return false;
    }
    DWORD mode = PIPE_READMODE_MESSAGE;
    if (!SetNamedPipeHandleState(pipe, &mode, nullptr, nullptr)) {
        const DWORD errorCode = GetLastError();
        CloseHandle(pipe);
        if (error) *error = QStringLiteral("Não foi possível configurar o canal seguro (erro %1).").arg(errorCode);
        return false;
    }

    Response received{};
    const bool writeOk = pipeTransfer(pipe, true, &request, sizeof(request), 5000);
    const bool readOk = writeOk && pipeTransfer(pipe, false, &received, sizeof(received), 180000);
    bool acknowledgementSent = false;
    if (readOk) {
        std::uint32_t acknowledgement = kPipeAckMagic;
        acknowledgementSent = pipeTransfer(pipe, true, &acknowledgement,
                                            sizeof(acknowledgement), 5000);
    }
    CloseHandle(pipe);
    if (!readOk || !acknowledgementSent || received.magic != kProtocolMagic ||
        received.version != kProtocolVersion) {
        if (error) *error = QStringLiteral("Resposta inválida do serviço VYTRIX.");
        return false;
    }
    if (response) *response = received;
    if (received.status != 0) {
        if (error) {
            *error = QString::fromUtf8(received.message);
            if (received.win32Error != 0)
                *error += QStringLiteral(" (erro Windows %1)").arg(received.win32Error);
        }
        return false;
    }
    return true;
#else
    Q_UNUSED(action)
    Q_UNUSED(resourceId)
    Q_UNUSED(value)
    Q_UNUSED(response)
    Q_UNUSED(serviceName)
    if (error) *error = QStringLiteral("O serviço VYTRIX só está disponível no Windows.");
    return false;
#endif
}

bool gamePerfIdForExecutable(const QString &executable, std::uint32_t &id)
{
    for (std::size_t i = 0; i < vytrix::service::kGamePerfTargets.size(); ++i) {
        if (executable == QString::fromUtf8(vytrix::service::kGamePerfTargets[i].executable.data(),
                                            static_cast<qsizetype>(vytrix::service::kGamePerfTargets[i].executable.size()))) {
            id = static_cast<std::uint32_t>(i);
            return true;
        }
    }
    return false;
}

bool ServiceClient::taskIdForName(const QString &name, std::uint32_t &id)
{
    static const QStringList ids{
        QStringLiteral("appcompat.appraiser"), QStringLiteral("appcompat.programdata"),
        QStringLiteral("ceip.consolidator"), QStringLiteral("ceip.usbceip")
    };
    const int index = ids.indexOf(name);
    if (index < 0) return false;
    id = static_cast<std::uint32_t>(index);
    return true;
}

namespace {
QVariantMap resultMap(bool ok, const vytrix::service::Response &r, const QString &error)
{
    using namespace vytrix::service;
    QVariantMap out;
    out.insert(QStringLiteral("ok"), ok);
    out.insert(QStringLiteral("skipped"), (r.flags & kFlagServiceSkipped) != 0);
    out.insert(QStringLiteral("stoppedNow"), (r.flags & kFlagServiceStoppedNow) != 0);
    out.insert(QStringLiteral("restored"), static_cast<int>(r.okCount));
    out.insert(QStringLiteral("failed"), static_cast<int>(r.failCount));
    out.insert(QStringLiteral("skippedCount"), static_cast<int>(r.skipCount));
    out.insert(QStringLiteral("win32Error"), static_cast<int>(r.win32Error));
    out.insert(QStringLiteral("message"), ok ? QString::fromUtf8(r.message) : error);
    return out;
}
}

QVariantMap ServiceClient::disableService(const QString &serviceName, bool comprehensive)
{
    vytrix::service::Response response{};
    QString error;
    const bool ok = send(vytrix::service::Action::DisableService, 0,
                         comprehensive ? vytrix::service::kModeComprehensive : vytrix::service::kModeConservative,
                         &response, &error, serviceName);
    return resultMap(ok, response, error);
}

QVariantMap ServiceClient::restoreServiceByName(const QString &serviceName)
{
    vytrix::service::Response response{};
    QString error;
    const bool ok = send(vytrix::service::Action::RestoreServiceByName, 0, 0, &response, &error, serviceName);
    return resultMap(ok, response, error);
}

QStringList ServiceClient::changedServiceNames()
{
    QStringList names;
    for (std::uint32_t index = 0; index < vytrix::service::kMaxLedgerListIndex; ++index) {
        vytrix::service::Response response{};
        QString error;
        if (!send(vytrix::service::Action::ListLedgerEntry, index, 0, &response, &error)) break;
        if ((response.flags & vytrix::service::kFlagServiceSkipped) != 0) {
            if (response.message[0] == '\0') break;   // fim da lista
            continue;                                     // nome demasiado longo: tratado pelo varrimento final
        }
        names.push_back(QString::fromUtf8(response.message));
    }
    return names;
}

QVariantMap ServiceClient::restoreAllServices()
{
    vytrix::service::Response response{};
    QString error;
    const bool ok = send(vytrix::service::Action::RestoreAllServices, 0, 0, &response, &error);
    QVariantMap out = resultMap(ok, response, error);
    if (!ok && out.value(QStringLiteral("message")).toString().isEmpty())
        out.insert(QStringLiteral("message"), QStringLiteral("Alguns serviços não puderam ser restaurados."));
    return out;
}

bool ServiceClient::setTaskEnabled(const QString &taskId, bool enabled, QString *error)
{
    std::uint32_t id = 0;
    if (!taskIdForName(taskId, id)) {
        if (error) *error = QStringLiteral("Tarefa fora da lista autorizada.");
        return false;
    }
    const bool success = send(vytrix::service::Action::SetTaskEnabled, id, enabled ? 1u : 0u, nullptr, error);
    if (success) refresh();
    return success;
}

bool ServiceClient::restoreTask(const QString &taskId, QString *error)
{
    std::uint32_t id = 0;
    if (!taskIdForName(taskId, id)) {
        if (error) *error = QStringLiteral("Tarefa fora da lista autorizada.");
        return false;
    }
    const bool success = send(vytrix::service::Action::RestoreTask, id, 0, nullptr, error);
    if (success) refresh();
    return success;
}

bool ServiceClient::restoreGamePerfPriority(const QString &executable, QString *error)
{
    std::uint32_t id = 0;
    if (!gamePerfIdForExecutable(executable, id)) {
        if (error) *error = QStringLiteral("Executável fora da lista Expert autorizada.");
        return false;
    }
    vytrix::service::Response response{};
    const bool success = send(vytrix::service::Action::RestoreGamePerfPriority, id, 0, &response, error);
    const QString message = success ? QString::fromUtf8(response.message)
                                    : (error && !error->isEmpty() ? *error : QStringLiteral("Não foi possível restaurar a prioridade original."));
    emit operationFinished(success, QStringLiteral("Restauro de prioridade do jogo"), message);
    if (success) refresh();
    return success;
}

bool ServiceClient::gamePerfSnapshotAvailable(const QString &executable) const
{
    std::uint32_t id = 0;
    return gamePerfIdForExecutable(executable, id) &&
           (m_gamePerfSnapshotMask & (1u << id)) != 0;
}

bool ServiceClient::restoreAll(QString *error)
{
    const bool success = send(vytrix::service::Action::RestoreAll, 0, 0, nullptr, error);
    if (success) refresh();
    return success;
}

void ServiceClient::refresh()
{
#ifdef _WIN32
    const QDir applicationDirectory(QCoreApplication::applicationDirPath());
    const QString adjacentService = applicationDirectory.filePath(QStringLiteral("VytrixService.exe"));
    const QString adjacentRecovery = applicationDirectory.filePath(QStringLiteral("VytrixRecovery.exe"));
    m_installAvailable = QFileInfo::exists(adjacentService) && QFileInfo::exists(adjacentRecovery);
    if (!m_installAvailable) {
        const QString installedService = configuredServiceExecutable();
        const QString installedRecovery = installedService.isEmpty() ? QString{} :
            QFileInfo(installedService).absoluteDir().filePath(QStringLiteral("VytrixRecovery.exe"));
        m_installAvailable = !installedService.isEmpty() && QFileInfo::exists(installedService) &&
                             QFileInfo::exists(installedRecovery);
    }

    SC_HANDLE manager = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (manager) {
        SC_HANDLE service = OpenServiceW(manager, vytrix::service::kServiceName, SERVICE_QUERY_STATUS);
        if (service) {
            m_installed = true;
            SERVICE_STATUS_PROCESS status{};
            DWORD needed = 0;
            if (QueryServiceStatusEx(service, SC_STATUS_PROCESS_INFO, reinterpret_cast<LPBYTE>(&status), sizeof(status), &needed))
                m_running = status.dwCurrentState == SERVICE_RUNNING;
            CloseServiceHandle(service);
        } else {
            m_installed = false;
            m_running = false;
        }
        CloseServiceHandle(manager);
    }
    vytrix::service::Response response{};
    QString ignored;
    m_connected = send(vytrix::service::Action::GetStatus, 0, 0, &response, &ignored);
    if (m_connected) {
        m_installed = true;
        m_running = true;
        m_failedBoots = static_cast<int>(response.failedBoots);
        m_snapshotCount = static_cast<int>(response.snapshotCount);
        m_changedServices = static_cast<int>(response.okCount);
        m_recoveryPending = (response.flags & 1u) != 0;
        m_expertRestorePointReady = (response.flags & (1u << 1)) != 0;
        m_gamePerfSnapshotMask = (response.flags >> 2) & ((1u << vytrix::service::kGamePerfTargetCount) - 1u);
    } else {
        m_expertRestorePointReady = false;
        m_gamePerfSnapshotMask = 0;
        m_changedServices = 0;
    }
#else
    m_installed = false;
    m_running = false;
    m_connected = false;
#endif
    updateStatusText();
    emit statusChanged();
}

void ServiceClient::updateStatusText()
{
    if (m_connected) {
        m_statusText = QStringLiteral("Serviço VYTRIX activo e comunicação segura disponível.");
    } else if (m_installed && m_running) {
        m_statusText = QStringLiteral("Serviço instalado, mas a versão do protocolo não responde. Usa Reparar / iniciar serviço para actualizar.");
    } else if (m_installed && !m_running) {
        m_statusText = QStringLiteral("Serviço instalado, mas parado ou indisponível.");
    } else if (m_installAvailable) {
        m_statusText = QStringLiteral("Serviço ainda não instalado. A instalação requer confirmação UAC uma única vez.");
    } else {
        m_statusText = QStringLiteral("Ficheiros do serviço não encontrados junto da aplicação.");
    }
}

bool ServiceClient::launchInstaller(const wchar_t *argument, const QString &title)
{
#ifdef _WIN32
    QString executable = QDir(QCoreApplication::applicationDirPath())
                             .filePath(QStringLiteral("VytrixService.exe"));
    if (!QFileInfo::exists(executable))
        executable = configuredServiceExecutable();
    if (executable.isEmpty() || !QFileInfo::exists(executable)) {
        emit operationFinished(false, title, QStringLiteral("VytrixService.exe não foi encontrado junto da aplicação nem no caminho registado pelo Windows."));
        return false;
    }
    const std::wstring path = QDir::toNativeSeparators(executable).toStdWString();
    SHELLEXECUTEINFOW info{};
    info.cbSize = sizeof(info);
    info.fMask = SEE_MASK_NOCLOSEPROCESS;
    info.lpVerb = L"runas";
    info.lpFile = path.c_str();
    info.lpParameters = argument;
    info.nShow = SW_HIDE;
    if (!ShellExecuteExW(&info)) {
        const DWORD error = GetLastError();
        emit operationFinished(false, title,
            error == ERROR_CANCELLED ? QStringLiteral("Pedido UAC cancelado.")
                                     : QStringLiteral("Não foi possível iniciar o instalador do serviço (erro %1).").arg(error));
        return false;
    }
    if (info.hProcess) CloseHandle(info.hProcess);
    QTimer::singleShot(2500, this, &ServiceClient::refresh);
    emit operationFinished(true, title, QStringLiteral("Pedido enviado com confirmação UAC. O estado será actualizado automaticamente."));
    return true;
#else
    Q_UNUSED(argument)
    emit operationFinished(false, title, QStringLiteral("Operação disponível apenas no Windows."));
    return false;
#endif
}

bool ServiceClient::installService()
{
    return launchInstaller(L"--install", QStringLiteral("Instalação do serviço"));
}

bool ServiceClient::uninstallService()
{
    return launchInstaller(L"--uninstall", QStringLiteral("Remoção do serviço"));
}

bool ServiceClient::createRestorePoint()
{
    QString error;
    const bool success = send(vytrix::service::Action::CreateRestorePoint, 0, 0, nullptr, &error);
    emit operationFinished(success, QStringLiteral("Ponto de restauro do Windows"), success
        ? QStringLiteral("Ponto de restauro criado com sucesso. As optimizações Expert autorizadas ficam desbloqueadas.") : error);
    if (success) refresh();
    return success;
}

void ServiceClient::markBootHealthy()
{
    QString ignored;
    send(vytrix::service::Action::MarkBootHealthy, 0, 0, nullptr, &ignored);
    refresh();
}
