#include "SystemOperations.h"

#include "Elevation.h"
#include "ServiceClient.h"
#include "SystemPolicy.h"
#include "Service/ServicePolicy.h"

#include <algorithm>
#include <string_view>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QVariantMap>
#include <QDateTime>
#include <QByteArray>
#include <QStringList>
#include <QDebug>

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
#include <powrprof.h>
#include <taskschd.h>
#include <objbase.h>
#include <oleauto.h>
#endif

namespace {

QString stateModeLabel(quint32 mode)
{
#ifdef _WIN32
    switch (mode) {
    case SERVICE_BOOT_START: return QStringLiteral("Arranque do sistema");
    case SERVICE_SYSTEM_START: return QStringLiteral("Arranque do sistema operativo");
    case SERVICE_AUTO_START: return QStringLiteral("Automático");
    case SERVICE_DEMAND_START: return QStringLiteral("Manual");
    case SERVICE_DISABLED: return QStringLiteral("Desativado");
    default: break;
    }
#else
    Q_UNUSED(mode)
#endif
    return QStringLiteral("Desconhecido");
}

QString errorFromWin32(quint32 code)
{
#ifdef _WIN32
    wchar_t *buffer = nullptr;
    const DWORD chars = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
                                       FORMAT_MESSAGE_IGNORE_INSERTS,
                                       nullptr, static_cast<DWORD>(code), 0,
                                       reinterpret_cast<LPWSTR>(&buffer), 0, nullptr);
    QString text = chars && buffer ? QString::fromWCharArray(buffer, static_cast<qsizetype>(chars)).trimmed()
                                   : QStringLiteral("Erro do Windows %1").arg(code);
    if (buffer) LocalFree(buffer);
    return text;
#else
    Q_UNUSED(code)
    return QStringLiteral("Operação disponível apenas no Windows.");
#endif
}

#ifdef _WIN32

class ServiceHandle final {
public:
    explicit ServiceHandle(SC_HANDLE value = nullptr) : handle(value) {}
    ~ServiceHandle() { if (handle) CloseServiceHandle(handle); }
    ServiceHandle(const ServiceHandle &) = delete;
    ServiceHandle &operator=(const ServiceHandle &) = delete;
    SC_HANDLE get() const { return handle; }
private:
    SC_HANDLE handle = nullptr;
};

struct ServiceInfo {
    bool exists = false;
    bool accessible = false;
    DWORD startType = SERVICE_DEMAND_START;
    bool delayedAutoStart = false;
    bool running = false;
    QString error;
};

ServiceInfo queryService(const QString &serviceId, DWORD access)
{
    ServiceInfo info;
    ServiceHandle manager(OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT));
    if (!manager.get()) {
        info.error = errorFromWin32(GetLastError());
        return info;
    }

    const std::wstring name = serviceId.toStdWString();
    ServiceHandle service(OpenServiceW(manager.get(), name.c_str(), access));
    if (!service.get()) {
        const DWORD error = GetLastError();
        info.exists = error != ERROR_SERVICE_DOES_NOT_EXIST;
        info.error = errorFromWin32(error);
        return info;
    }
    info.exists = true;
    info.accessible = true;

    DWORD needed = 0;
    QueryServiceConfigW(service.get(), nullptr, 0, &needed);
    if (GetLastError() != ERROR_INSUFFICIENT_BUFFER || needed == 0) {
        info.error = errorFromWin32(GetLastError());
        info.accessible = false;
        return info;
    }
    std::vector<BYTE> configBuffer(needed);
    auto *config = reinterpret_cast<QUERY_SERVICE_CONFIGW *>(configBuffer.data());
    if (!QueryServiceConfigW(service.get(), config, needed, &needed)) {
        info.error = errorFromWin32(GetLastError());
        info.accessible = false;
        return info;
    }
    info.startType = config->dwStartType;

    SERVICE_STATUS_PROCESS status{};
    DWORD statusBytes = 0;
    if (QueryServiceStatusEx(service.get(), SC_STATUS_PROCESS_INFO,
                             reinterpret_cast<LPBYTE>(&status), sizeof(status), &statusBytes)) {
        info.running = status.dwCurrentState == SERVICE_RUNNING ||
                       status.dwCurrentState == SERVICE_START_PENDING;
    }

    SERVICE_DELAYED_AUTO_START_INFO delayed{};
    DWORD delayedBytes = 0;
    if (QueryServiceConfig2W(service.get(), SERVICE_CONFIG_DELAYED_AUTO_START_INFO,
                             reinterpret_cast<LPBYTE>(&delayed), sizeof(delayed), &delayedBytes)) {
        info.delayedAutoStart = delayed.fDelayedAutostart != FALSE;
    }
    return info;
}

bool writeServiceStartup(const QString &serviceId, DWORD startType, bool delayedAutoStart, QString &error)
{
    ServiceHandle manager(OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT));
    if (!manager.get()) {
        error = errorFromWin32(GetLastError());
        return false;
    }
    const std::wstring name = serviceId.toStdWString();
    ServiceHandle service(OpenServiceW(manager.get(), name.c_str(), SERVICE_QUERY_CONFIG | SERVICE_CHANGE_CONFIG));
    if (!service.get()) {
        error = errorFromWin32(GetLastError());
        return false;
    }
    if (!ChangeServiceConfigW(service.get(), SERVICE_NO_CHANGE, startType, SERVICE_NO_CHANGE,
                              nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr)) {
        error = errorFromWin32(GetLastError());
        return false;
    }
    if (startType == SERVICE_AUTO_START) {
        SERVICE_DELAYED_AUTO_START_INFO delayed{};
        delayed.fDelayedAutostart = delayedAutoStart ? TRUE : FALSE;
        if (!ChangeServiceConfig2W(service.get(), SERVICE_CONFIG_DELAYED_AUTO_START_INFO, &delayed)) {
            error = errorFromWin32(GetLastError());
            return false;
        }
    }
    return true;
}

class ComScope final {
public:
    ComScope() : result(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)),
                 owns(SUCCEEDED(result)) {}
    ~ComScope() { if (owns) CoUninitialize(); }
    bool ok() const { return SUCCEEDED(result) || result == RPC_E_CHANGED_MODE; }
    HRESULT status() const { return result; }
private:
    HRESULT result;
    bool owns;
};

template <typename T>
class ComOwner final {
public:
    ComOwner() = default;
    ~ComOwner() { reset(); }
    ComOwner(const ComOwner &) = delete;
    ComOwner &operator=(const ComOwner &) = delete;
    T **put() { reset(); return &value; }
    T *get() const { return value; }
    void reset() { if (value) { value->Release(); value = nullptr; } }
private:
    T *value = nullptr;
};

QString errorFromHresult(HRESULT hr)
{
    DWORD code = static_cast<DWORD>(hr);
    if (HRESULT_FACILITY(hr) == FACILITY_WIN32)
        code = HRESULT_CODE(hr);
    return errorFromWin32(code);
}

bool openScheduledTask(const QString &fullPath, ComScope &com,
                       ComOwner<ITaskService> &service,
                       ComOwner<ITaskFolder> &folder,
                       ComOwner<IRegisteredTask> &task,
                       QString &error, bool &exists)
{
    exists = false;
    if (!com.ok()) {
        error = errorFromHresult(com.status());
        return false;
    }

    HRESULT hr = CoCreateInstance(CLSID_TaskScheduler, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_ITaskService, reinterpret_cast<void **>(service.put()));
    if (FAILED(hr)) {
        error = errorFromHresult(hr);
        return false;
    }

    VARIANT empty;
    VariantInit(&empty);
    hr = service.get()->Connect(empty, empty, empty, empty);
    if (FAILED(hr)) {
        error = errorFromHresult(hr);
        return false;
    }

    const qsizetype split = fullPath.lastIndexOf(QLatin1Char('\\'));
    if (split <= 0 || split >= fullPath.size() - 1) {
        error = QStringLiteral("Caminho da tarefa inválido.");
        return false;
    }
    const QString folderPath = fullPath.left(split);
    const QString taskName = fullPath.mid(split + 1);
    BSTR folderBstr = SysAllocString(reinterpret_cast<const OLECHAR *>(folderPath.utf16()));
    if (!folderBstr) {
        error = QStringLiteral("Não foi possível alocar o caminho da tarefa.");
        return false;
    }
    hr = service.get()->GetFolder(folderBstr, folder.put());
    SysFreeString(folderBstr);
    if (FAILED(hr)) {
        if (HRESULT_FACILITY(hr) == FACILITY_WIN32 &&
            (HRESULT_CODE(hr) == ERROR_FILE_NOT_FOUND || HRESULT_CODE(hr) == ERROR_PATH_NOT_FOUND)) {
            exists = false;
            return true;
        }
        error = errorFromHresult(hr);
        return false;
    }

    BSTR taskBstr = SysAllocString(reinterpret_cast<const OLECHAR *>(taskName.utf16()));
    if (!taskBstr) {
        error = QStringLiteral("Não foi possível alocar o nome da tarefa.");
        return false;
    }
    hr = folder.get()->GetTask(taskBstr, task.put());
    SysFreeString(taskBstr);
    if (FAILED(hr)) {
        if (HRESULT_FACILITY(hr) == FACILITY_WIN32 &&
            (HRESULT_CODE(hr) == ERROR_FILE_NOT_FOUND || HRESULT_CODE(hr) == ERROR_PATH_NOT_FOUND)) {
            exists = false;
            return true;
        }
        error = errorFromHresult(hr);
        return false;
    }
    exists = true;
    return true;
}

bool readTaskEnabled(const QString &path, bool &enabled, bool &exists, QString &error)
{
    ComScope com;
    ComOwner<ITaskService> service;
    ComOwner<ITaskFolder> folder;
    ComOwner<IRegisteredTask> task;
    if (!openScheduledTask(path, com, service, folder, task, error, exists))
        return false;
    if (!exists) return true;
    VARIANT_BOOL value = VARIANT_FALSE;
    const HRESULT hr = task.get()->get_Enabled(&value);
    if (FAILED(hr)) {
        error = errorFromHresult(hr);
        return false;
    }
    enabled = value == VARIANT_TRUE;
    return true;
}

bool writeTaskEnabled(const QString &path, bool enabled, QString &error)
{
    ComScope com;
    ComOwner<ITaskService> service;
    ComOwner<ITaskFolder> folder;
    ComOwner<IRegisteredTask> task;
    bool exists = false;
    if (!openScheduledTask(path, com, service, folder, task, error, exists))
        return false;
    if (!exists) {
        error = QStringLiteral("A tarefa já não existe no Agendador do Windows.");
        return false;
    }
    const HRESULT hr = task.get()->put_Enabled(enabled ? VARIANT_TRUE : VARIANT_FALSE);
    if (FAILED(hr)) {
        error = errorFromHresult(hr);
        return false;
    }
    bool actual = false;
    bool stillExists = false;
    if (!readTaskEnabled(path, actual, stillExists, error)) return false;
    if (!stillExists || actual != enabled) {
        error = QStringLiteral("O Agendador não confirmou o estado pedido.");
        return false;
    }
    return true;
}

QString guidToString(const GUID &guid)
{
    wchar_t buffer[64]{};
    if (!StringFromGUID2(guid, buffer, 64)) return {};
    return QString::fromWCharArray(buffer);
}

bool stringToGuid(const QString &value, GUID &guid)
{
    const std::wstring wide = value.toStdWString();
    return SUCCEEDED(CLSIDFromString(wide.c_str(), &guid));
}

QString readPowerName(const GUID &guid)
{
    DWORD bytes = 0;
    DWORD status = PowerReadFriendlyName(nullptr, &guid, nullptr, nullptr, nullptr, &bytes);
    if (status != ERROR_SUCCESS || bytes == 0) return QStringLiteral("Plano de energia");
    std::vector<BYTE> buffer(bytes + sizeof(wchar_t), 0);
    status = PowerReadFriendlyName(nullptr, &guid, nullptr, nullptr, buffer.data(), &bytes);
    if (status != ERROR_SUCCESS) return QStringLiteral("Plano de energia");
    return QString::fromWCharArray(reinterpret_cast<const wchar_t *>(buffer.data())).trimmed();
}

bool activePowerGuid(GUID &guid, QString &error)
{
    GUID *active = nullptr;
    const DWORD status = PowerGetActiveScheme(nullptr, &active);
    if (status != ERROR_SUCCESS || !active) {
        error = errorFromWin32(status);
        if (active) LocalFree(active);
        return false;
    }
    guid = *active;
    LocalFree(active);
    return true;
}

struct PowerSettingChange {
    const wchar_t *subgroup;
    const wchar_t *setting;
    DWORD value;
    const wchar_t *label;
};

constexpr PowerSettingChange kGamePowerSettings[] = {
    {L"{54533251-82be-4824-96c1-47b60b740d00}", L"{893dee8e-2bef-41e0-89c6-b55d0929964c}", 100, L"CPU mínimo a 100% (ligado à corrente)"},
    {L"{54533251-82be-4824-96c1-47b60b740d00}", L"{bc5038f7-23e0-4960-96da-33abaf5935ec}", 100, L"CPU máximo a 100% (ligado à corrente)"},
    {L"{54533251-82be-4824-96c1-47b60b740d00}", L"{0cc5b647-c1df-4637-891a-dec35c318583}", 100, L"Mínimo de núcleos ativos a 100% (se suportado)"},
    {L"{54533251-82be-4824-96c1-47b60b740d00}", L"{36687f9e-e3a5-4dbf-b1dc-15eb381c6863}", 0, L"Preferência de desempenho do CPU máxima (se suportada)"},
    {L"{54533251-82be-4824-96c1-47b60b740d00}", L"{be337238-0d82-4146-a960-4f3749d470c7}", 2, L"Boost do CPU em modo agressivo (se suportado)"},
    {L"{2a737441-1930-4402-8d77-b2bebba308a3}", L"{48e6b7a6-50f5-4782-a5d4-53bb8f07e226}", 0, L"Suspensão seletiva USB desligada (ligado à corrente)"},
    {L"{501a4d13-42af-4429-9fd1-a8218c268e20}", L"{ee12f906-d277-404b-b6da-e5fa1a576df5}", 0, L"Poupança de energia PCIe desligada (ligado à corrente)"}
};

#endif // _WIN32

} // namespace

SystemOperations::SystemOperations(const QString &stateFile, ServiceClient *serviceClient, QObject *parent)
    : QObject(parent), m_stateFile(stateFile), m_serviceClient(serviceClient)
{
    m_stateReady = loadState();
    if (m_serviceClient) {
        connect(m_serviceClient, &ServiceClient::statusChanged, this, [this] {
            emit privilegeAvailabilityChanged();
        });
    }
    refresh();
}

bool SystemOperations::isAdmin() const
{
    return Elevation::isAdmin();
}

bool SystemOperations::privilegedOperationsAvailable() const
{
    return isAdmin() || (m_serviceClient && m_serviceClient->connected());
}

bool SystemOperations::loadState()
{
    m_state = {};
    m_stateError.clear();
    QFile file(m_stateFile);
    if (!file.exists()) return true;
    if (!file.open(QIODevice::ReadOnly)) {
        m_stateError = file.errorString();
        qWarning().noquote() << "VYTRIX: não foi possível abrir o estado de Serviços/Energia:" << m_stateError;
        return false;
    }
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        m_stateError = parseError.error == QJsonParseError::NoError
            ? QStringLiteral("O conteúdo não é um objecto JSON válido.")
            : parseError.errorString();
        qWarning().noquote() << "VYTRIX: não foi possível ler o estado de Serviços/Energia:" << m_stateError;
        return false;
    }
    m_state = doc.object();
    return true;
}

bool SystemOperations::saveState(QString *error) const
{
    const QFileInfo info(m_stateFile);
    if (!QDir().mkpath(info.absolutePath())) {
        if (error) *error = QStringLiteral("Não foi possível criar a pasta de estado do VYTRIX.");
        return false;
    }
    QSaveFile file(m_stateFile);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error) *error = file.errorString();
        return false;
    }
    const QByteArray payload = QJsonDocument(m_state).toJson(QJsonDocument::Indented);
    if (file.write(payload) != payload.size()) {
        if (error) *error = file.errorString();
        file.cancelWriting();
        return false;
    }
    if (!file.commit()) {
        if (error) *error = file.errorString();
        return false;
    }
    return true;
}

void SystemOperations::finish(bool success, const QString &title, const QString &message)
{
    m_lastMessage = message;
    if (m_quiet) return;
    emit operationFinished(success, title, message);
    refresh();
}

bool SystemOperations::ensureStateReady(const QString &title)
{
    if (m_stateReady) return true;
    finish(false, title,
           QStringLiteral("As operações foram bloqueadas porque o ficheiro de estado não pôde ser lido. Não será feita nenhuma alteração ao Windows. Corrige ou recupera o ficheiro antes de continuar. Detalhe: %1")
               .arg(m_stateError));
    return false;
}

void SystemOperations::refresh()
{
    m_tasks.clear();
    const QJsonObject serviceSnapshots = m_state.value(QStringLiteral("services")).toObject();
    const QJsonObject taskSnapshots = m_state.value(QStringLiteral("tasks")).toObject();

    for (const auto &policy : vytrix::system::kManagedTasks) {
        const QString id = QString::fromUtf8(policy.id.data(), static_cast<qsizetype>(policy.id.size()));
        const QString path = QString::fromUtf8(policy.path.data(), static_cast<qsizetype>(policy.path.size()));
        QVariantMap item;
        item.insert(QStringLiteral("id"), id);
        item.insert(QStringLiteral("title"), QString::fromUtf8(policy.title.data(), static_cast<qsizetype>(policy.title.size())));
        item.insert(QStringLiteral("description"), QString::fromUtf8(policy.description.data(), static_cast<qsizetype>(policy.description.size())));
        item.insert(QStringLiteral("path"), path);
        item.insert(QStringLiteral("risk"), QString::fromUtf8(policy.risk.data(), static_cast<qsizetype>(policy.risk.size())));
        item.insert(QStringLiteral("changed"), taskSnapshots.contains(id));
#ifdef _WIN32
        bool enabled = false;
        bool exists = false;
        QString error;
        const bool ok = readTaskEnabled(path, enabled, exists, error);
        item.insert(QStringLiteral("present"), ok && exists);
        item.insert(QStringLiteral("enabled"), enabled);
        item.insert(QStringLiteral("error"), error);
#else
        item.insert(QStringLiteral("present"), false);
        item.insert(QStringLiteral("enabled"), false);
        item.insert(QStringLiteral("error"), QStringLiteral("Disponível apenas no Windows."));
#endif
        m_tasks.push_back(item);
    }

#ifdef _WIN32
    GUID active{};
    QString powerError;
    if (activePowerGuid(active, powerError)) {
        m_activePowerGuid = guidToString(active);
        m_activePowerPlan = readPowerName(active);
    } else {
        m_activePowerGuid.clear();
        m_activePowerPlan = QStringLiteral("Indisponível: %1").arg(powerError);
    }
    const QJsonObject powerSnapshot = m_state.value(QStringLiteral("power")).toObject();
    m_powerRestoreAvailable = !powerSnapshot.isEmpty();
    m_gamePlanActive = m_powerRestoreAvailable &&
        m_activePowerGuid.compare(powerSnapshot.value(QStringLiteral("createdGuid")).toString(), Qt::CaseInsensitive) == 0;
#else
    m_activePowerGuid.clear();
    m_activePowerPlan = QStringLiteral("Disponível apenas no Windows");
    m_powerRestoreAvailable = false;
    m_gamePlanActive = false;
#endif
    emit scheduledTasksChanged();
    emit powerChanged();
}

bool SystemOperations::restoreService(const QString &serviceId)
{
    const auto &legacy = vytrix::service::kLegacyServiceNames;
    if (std::none_of(legacy.begin(), legacy.end(), [&](std::string_view name) {
            return serviceId.compare(QString::fromUtf8(name.data(), static_cast<qsizetype>(name.size())), Qt::CaseInsensitive) == 0; })) {
        finish(false, QStringLiteral("Serviços"), QStringLiteral("Este snapshot não pertence ao formato antigo do VYTRIX."));
        return false;
    }
    if (!ensureStateReady(QStringLiteral("Serviços"))) return false;
#ifndef _WIN32
    finish(false, QStringLiteral("Serviços"), QStringLiteral("Esta operação só está disponível no Windows."));
    return false;
#else
    const bool useService = m_serviceClient && m_serviceClient->connected();
    if (!isAdmin() && !useService) {
        finish(false, QStringLiteral("Serviço VYTRIX necessário"), QStringLiteral("Instala ou inicia o Serviço VYTRIX para restaurar esta alteração sem elevar a aplicação."));
        return false;
    }
    QJsonObject snapshots = m_state.value(QStringLiteral("services")).toObject();
    if (!snapshots.contains(serviceId)) {
        finish(true, QStringLiteral("Serviços"), QStringLiteral("Não existe alteração do VYTRIX para repor neste serviço."));
        return true;
    }
    const QJsonObject original = snapshots.value(serviceId).toObject();
    const int storedStartType = original.value(QStringLiteral("startType")).toInt(-1);
    if (storedStartType != SERVICE_AUTO_START && storedStartType != SERVICE_DEMAND_START &&
        storedStartType != SERVICE_DISABLED) {
        finish(false, QStringLiteral("Restauro do serviço"), QStringLiteral("O snapshot contém um tipo de arranque inválido para este serviço. Foi mantido sem aplicar alterações."));
        return false;
    }
    const DWORD startType = static_cast<DWORD>(storedStartType);
    const bool delayed = original.value(QStringLiteral("delayedAutoStart")).toBool();
    QString error;
    bool restored = false;
    if (useService) {
        const QVariantMap viaService = m_serviceClient->restoreServiceByName(serviceId);
        restored = viaService.value(QStringLiteral("ok")).toBool();
        if (!restored) error = viaService.value(QStringLiteral("message")).toString();
    } else {
        restored = writeServiceStartup(serviceId, startType, delayed, error);
    }
    ServiceInfo verified = restored
        ? queryService(serviceId, SERVICE_QUERY_CONFIG | SERVICE_QUERY_STATUS)
        : ServiceInfo{};
    const auto matchesOriginal = [&] {
        return verified.accessible && verified.startType == startType &&
               (startType != SERVICE_AUTO_START || verified.delayedAutoStart == delayed);
    };
    // Snapshots locais de versões anteriores à instalação do serviço não estão
    // necessariamente no ledger SYSTEM. Se a aplicação já é administradora,
    // completa o restauro com a API directa; caso contrário mantém o snapshot.
    if ((!restored || !matchesOriginal()) && useService && isAdmin()) {
        restored = writeServiceStartup(serviceId, startType, delayed, error);
        if (restored) verified = queryService(serviceId, SERVICE_QUERY_CONFIG | SERVICE_QUERY_STATUS);
    }
    if (!restored || !matchesOriginal()) {
        finish(false, QStringLiteral("Restauro não confirmado"), error.isEmpty()
            ? QStringLiteral("O serviço privilegiado não tinha um snapshot que correspondesse ao estado local. O snapshot foi mantido; executa o VYTRIX como administrador para concluir este restauro antigo.")
            : error);
        return false;
    }
    snapshots.remove(serviceId);
    m_state.insert(QStringLiteral("services"), snapshots);
    QString saveError;
    if (!saveState(&saveError)) {
        finish(false, QStringLiteral("Restauro parcial"), QStringLiteral("O serviço foi reposto, mas não foi possível atualizar o ficheiro de estado: %1").arg(saveError));
        return false;
    }
    finish(true, QStringLiteral("Serviço restaurado"), QStringLiteral("O tipo de arranque original foi reposto e verificado."));
    return true;
#endif
}

QVariantMap SystemOperations::restoreLegacyServiceSnapshots()
{
    QVariantMap out;
    int restored = 0, failed = 0;
    QStringList failures;
    const QStringList ids = m_state.value(QStringLiteral("services")).toObject().keys();
    m_quiet = true;
    for (const QString &id : ids) {
        if (restoreService(id)) ++restored;
        else { ++failed; failures << id + QStringLiteral(": ") + m_lastMessage; }
    }
    m_quiet = false;
    refresh();
    out.insert(QStringLiteral("restored"), restored);
    out.insert(QStringLiteral("failed"), failed);
    out.insert(QStringLiteral("message"), failures.join(QStringLiteral("; ")));
    return out;
}

bool SystemOperations::disableScheduledTask(const QString &taskId)
{
    const auto *policy = vytrix::system::findTask(taskId.toStdString());
    if (!policy) {
        finish(false, QStringLiteral("Tarefas agendadas"), QStringLiteral("Tarefa não permitida pelo catálogo fechado do VYTRIX."));
        return false;
    }
    if (!ensureStateReady(QStringLiteral("Tarefas agendadas"))) return false;
#ifndef _WIN32
    finish(false, QStringLiteral("Tarefas agendadas"), QStringLiteral("Esta operação só está disponível no Windows."));
    return false;
#else
    const bool useService = m_serviceClient && m_serviceClient->connected();
    if (!isAdmin() && !useService) {
        finish(false, QStringLiteral("Serviço VYTRIX necessário"), QStringLiteral("Instala o Serviço VYTRIX na secção Gestão do serviço. A instalação pede UAC uma única vez; as alterações seguintes usam o pipe protegido."));
        return false;
    }
    const QString path = QString::fromUtf8(policy->path.data(), static_cast<qsizetype>(policy->path.size()));
    bool enabled = false;
    bool exists = false;
    QString error;
    if (!readTaskEnabled(path, enabled, exists, error)) {
        finish(false, QStringLiteral("Tarefas agendadas"), error);
        return false;
    }
    if (!exists) {
        finish(false, QStringLiteral("Tarefas agendadas"), QStringLiteral("Esta tarefa não está instalada nesta versão do Windows."));
        return false;
    }
    if (!enabled) {
        finish(true, QStringLiteral("Tarefas agendadas"), QStringLiteral("A tarefa já está desativada."));
        return true;
    }
    QJsonObject snapshots = m_state.value(QStringLiteral("tasks")).toObject();
    const bool hadSnapshot = snapshots.contains(taskId);
    if (!hadSnapshot) {
        QJsonObject original;
        original.insert(QStringLiteral("enabled"), enabled);
        original.insert(QStringLiteral("capturedAt"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
        snapshots.insert(taskId, original);
        m_state.insert(QStringLiteral("tasks"), snapshots);
        QString saveError;
        if (!saveState(&saveError)) {
            snapshots.remove(taskId);
            m_state.insert(QStringLiteral("tasks"), snapshots);
            finish(false, QStringLiteral("Tarefas agendadas"), QStringLiteral("Não foi possível guardar o estado original: %1").arg(saveError));
            return false;
        }
    }
    const bool applied = useService
        ? m_serviceClient->setTaskEnabled(taskId, false, &error)
        : writeTaskEnabled(path, false, error);
    if (!applied) {
        finish(false, QStringLiteral("Tarefas agendadas"), error);
        return false;
    }
    finish(true, QStringLiteral("Tarefa desativada"), QStringLiteral("A tarefa foi desativada e o estado original ficou guardado para restauro."));
    return true;
#endif
}

bool SystemOperations::restoreScheduledTask(const QString &taskId)
{
    const auto *policy = vytrix::system::findTask(taskId.toStdString());
    if (!policy) {
        finish(false, QStringLiteral("Tarefas agendadas"), QStringLiteral("Tarefa não permitida pelo catálogo fechado do VYTRIX."));
        return false;
    }
    if (!ensureStateReady(QStringLiteral("Tarefas agendadas"))) return false;
#ifndef _WIN32
    finish(false, QStringLiteral("Tarefas agendadas"), QStringLiteral("Esta operação só está disponível no Windows."));
    return false;
#else
    const bool useService = m_serviceClient && m_serviceClient->connected();
    if (!isAdmin() && !useService) {
        finish(false, QStringLiteral("Serviço VYTRIX necessário"), QStringLiteral("Instala ou inicia o Serviço VYTRIX para restaurar esta alteração sem elevar a aplicação."));
        return false;
    }
    QJsonObject snapshots = m_state.value(QStringLiteral("tasks")).toObject();
    if (!snapshots.contains(taskId)) {
        finish(true, QStringLiteral("Tarefas agendadas"), QStringLiteral("Não existe alteração do VYTRIX para repor nesta tarefa."));
        return true;
    }
    const QJsonObject original = snapshots.value(taskId).toObject();
    // O caminho vem sempre do catálogo compilado, nunca do ficheiro de estado local.
    const QString path = QString::fromUtf8(policy->path.data(), static_cast<qsizetype>(policy->path.size()));
    const QJsonValue enabledValue = original.value(QStringLiteral("enabled"));
    if (!enabledValue.isBool()) {
        finish(false, QStringLiteral("Restauro da tarefa"), QStringLiteral("O snapshot contém um estado inválido. Foi mantido sem aplicar alterações."));
        return false;
    }
    const bool enabled = enabledValue.toBool();
    QString error;
    bool restored = useService
        ? m_serviceClient->restoreTask(taskId, &error)
        : writeTaskEnabled(path, enabled, error);
    bool verified = false;
    bool exists = false;
    bool readBack = restored && readTaskEnabled(path, verified, exists, error) && exists && verified == enabled;
    if ((!restored || !readBack) && useService && isAdmin()) {
        restored = writeTaskEnabled(path, enabled, error);
        readBack = restored && readTaskEnabled(path, verified, exists, error) && exists && verified == enabled;
    }
    if (!restored || !readBack) {
        finish(false, QStringLiteral("Restauro não confirmado"), error.isEmpty()
            ? QStringLiteral("O serviço privilegiado não tinha um snapshot correspondente ao estado local. O snapshot foi mantido; executa o VYTRIX como administrador para concluir este restauro antigo.")
            : error);
        return false;
    }
    snapshots.remove(taskId);
    m_state.insert(QStringLiteral("tasks"), snapshots);
    QString saveError;
    if (!saveState(&saveError)) {
        finish(false, QStringLiteral("Restauro parcial"), QStringLiteral("A tarefa foi reposta, mas o ficheiro de estado não pôde ser atualizado: %1").arg(saveError));
        return false;
    }
    finish(true, QStringLiteral("Tarefa restaurada"), QStringLiteral("O estado original da tarefa foi reposto e verificado."));
    return true;
#endif
}

bool SystemOperations::activateGamePlan()
{
    if (!ensureStateReady(QStringLiteral("Energia"))) return false;
#ifndef _WIN32
    finish(false, QStringLiteral("Energia"), QStringLiteral("Esta operação só está disponível no Windows."));
    return false;
#else
    if (m_powerRestoreAvailable) {
        if (m_gamePlanActive) {
            finish(true, QStringLiteral("VYTRIX Jogo"), QStringLiteral("O plano VYTRIX Jogo já está ativo."));
            return true;
        }
        finish(false, QStringLiteral("Restauro pendente"), QStringLiteral("Existe um plano VYTRIX anterior guardado. Restaura primeiro o plano original."));
        return false;
    }

    GUID original{};
    QString error;
    if (!activePowerGuid(original, error)) {
        finish(false, QStringLiteral("Energia"), error);
        return false;
    }
    GUID *duplicated = nullptr;
    DWORD status = PowerDuplicateScheme(nullptr, &original, &duplicated);
    if (status != ERROR_SUCCESS || !duplicated) {
        if (duplicated) LocalFree(duplicated);
        finish(false, QStringLiteral("Energia"), errorFromWin32(status));
        return false;
    }
    const GUID created = *duplicated;
    LocalFree(duplicated);

    const wchar_t name[] = L"VYTRIX Jogo";
    status = PowerWriteFriendlyName(nullptr, &created, nullptr, nullptr,
                                    reinterpret_cast<PUCHAR>(const_cast<wchar_t *>(name)),
                                    static_cast<DWORD>(sizeof(name)));
    if (status != ERROR_SUCCESS) {
        PowerDeleteScheme(nullptr, &created);
        finish(false, QStringLiteral("VYTRIX Jogo"), QStringLiteral("Não foi possível atribuir o nome ao novo plano: %1").arg(errorFromWin32(status)));
        return false;
    }

    QJsonObject powerSnapshot;
    powerSnapshot.insert(QStringLiteral("originalGuid"), guidToString(original));
    powerSnapshot.insert(QStringLiteral("createdGuid"), guidToString(created));
    powerSnapshot.insert(QStringLiteral("capturedAt"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
    m_state.insert(QStringLiteral("power"), powerSnapshot);
    QString saveError;
    if (!saveState(&saveError)) {
        PowerDeleteScheme(nullptr, &created);
        m_state.remove(QStringLiteral("power"));
        finish(false, QStringLiteral("VYTRIX Jogo"), QStringLiteral("Não foi possível guardar o plano original: %1").arg(saveError));
        return false;
    }

    QStringList applied;
    QStringList skipped;
    for (const PowerSettingChange &setting : kGamePowerSettings) {
        GUID subgroup{};
        GUID settingGuid{};
        if (!stringToGuid(QString::fromWCharArray(setting.subgroup), subgroup) ||
            !stringToGuid(QString::fromWCharArray(setting.setting), settingGuid)) {
            skipped << QString::fromWCharArray(setting.label);
            continue;
        }
        status = PowerWriteACValueIndex(nullptr, &created, &subgroup, &settingGuid, setting.value);
        if (status != ERROR_SUCCESS) {
            skipped << QStringLiteral("%1 (%2)").arg(QString::fromWCharArray(setting.label), errorFromWin32(status));
            continue; // Definições não expostas pelo hardware/Windows não são forçadas.
        }
        DWORD actual = 0;
        status = PowerReadACValueIndex(nullptr, &created, &subgroup, &settingGuid, &actual);
        if (status != ERROR_SUCCESS || actual != setting.value) {
            PowerDeleteScheme(nullptr, &created);
            m_state.remove(QStringLiteral("power"));
            saveState();
            finish(false, QStringLiteral("Verificação do plano falhou"), QStringLiteral("O Windows não confirmou a definição '%1'. O plano criado foi removido e o plano original não foi alterado.").arg(QString::fromWCharArray(setting.label)));
            return false;
        }
        applied << QString::fromWCharArray(setting.label);
    }

    if (applied.isEmpty()) {
        PowerDeleteScheme(nullptr, &created);
        m_state.remove(QStringLiteral("power"));
        saveState();
        finish(false, QStringLiteral("VYTRIX Jogo"), QStringLiteral("Este computador não expôs nenhuma das definições de energia suportadas. Não foi ativado qualquer plano."));
        return false;
    }

    status = PowerSetActiveScheme(nullptr, &created);
    if (status != ERROR_SUCCESS) {
        PowerDeleteScheme(nullptr, &created);
        m_state.remove(QStringLiteral("power"));
        saveState();
        finish(false, QStringLiteral("VYTRIX Jogo"), QStringLiteral("Não foi possível ativar o plano: %1").arg(errorFromWin32(status)));
        return false;
    }
    GUID verified{};
    QString verifyError;
    if (!activePowerGuid(verified, verifyError) || IsEqualGUID(verified, created) == FALSE) {
        PowerSetActiveScheme(nullptr, &original);
        PowerDeleteScheme(nullptr, &created);
        m_state.remove(QStringLiteral("power"));
        saveState();
        finish(false, QStringLiteral("Verificação do plano falhou"), QStringLiteral("O Windows não confirmou o plano ativo. Foi pedido o regresso ao plano original. %1").arg(verifyError));
        return false;
    }

    powerSnapshot.insert(QStringLiteral("appliedSettings"), QJsonArray::fromStringList(applied));
    powerSnapshot.insert(QStringLiteral("skippedSettings"), QJsonArray::fromStringList(skipped));
    m_state.insert(QStringLiteral("power"), powerSnapshot);
    if (!saveState(&saveError)) {
        // O plano está ativo mas a cópia final do estado falhou: repõe de imediato.
        PowerSetActiveScheme(nullptr, &original);
        PowerDeleteScheme(nullptr, &created);
        m_state.remove(QStringLiteral("power"));
        saveState();
        finish(false, QStringLiteral("VYTRIX Jogo"), QStringLiteral("Não foi possível guardar o resultado. O plano original foi reativado."));
        return false;
    }
    finish(true, QStringLiteral("VYTRIX Jogo ativado"),
           QStringLiteral("Plano criado a partir do plano atual e ativado. %1 definição(ões) AC verificadas; %2 não estavam disponíveis. Pode aumentar consumo e temperatura. O plano original ficou guardado para restauro.")
               .arg(applied.size()).arg(skipped.size()));
    return true;
#endif
}

bool SystemOperations::restorePowerPlan()
{
    if (!ensureStateReady(QStringLiteral("Energia"))) return false;
#ifndef _WIN32
    finish(false, QStringLiteral("Energia"), QStringLiteral("Esta operação só está disponível no Windows."));
    return false;
#else
    QJsonObject powerSnapshot = m_state.value(QStringLiteral("power")).toObject();
    if (powerSnapshot.isEmpty()) {
        finish(true, QStringLiteral("Energia"), QStringLiteral("Não existe um plano VYTRIX pendente para restaurar."));
        return true;
    }
    GUID original{};
    GUID created{};
    if (!stringToGuid(powerSnapshot.value(QStringLiteral("originalGuid")).toString(), original) ||
        !stringToGuid(powerSnapshot.value(QStringLiteral("createdGuid")).toString(), created)) {
        finish(false, QStringLiteral("Restauro de energia"), QStringLiteral("O snapshot contém identificadores inválidos. Não foi aplicada nenhuma alteração."));
        return false;
    }

    DWORD status = PowerSetActiveScheme(nullptr, &original);
    if (status != ERROR_SUCCESS) {
        finish(false, QStringLiteral("Restauro de energia"), QStringLiteral("Não foi possível reativar o plano original: %1. O snapshot foi mantido.").arg(errorFromWin32(status)));
        return false;
    }
    GUID verified{};
    QString error;
    if (!activePowerGuid(verified, error) || IsEqualGUID(verified, original) == FALSE) {
        finish(false, QStringLiteral("Restauro não verificado"), QStringLiteral("O Windows não confirmou o plano original como ativo. O snapshot foi mantido. %1").arg(error));
        return false;
    }

    if (IsEqualGUID(created, original) == FALSE) {
        status = PowerDeleteScheme(nullptr, &created);
        if (status != ERROR_SUCCESS && status != ERROR_FILE_NOT_FOUND) {
            finish(false, QStringLiteral("Restauro parcial"), QStringLiteral("O plano original está ativo, mas não foi possível remover o plano VYTRIX duplicado: %1. O snapshot foi mantido para nova tentativa.").arg(errorFromWin32(status)));
            return false;
        }
    }
    m_state.remove(QStringLiteral("power"));
    QString saveError;
    if (!saveState(&saveError)) {
        finish(false, QStringLiteral("Restauro parcial"), QStringLiteral("O plano original foi reativado e o plano duplicado removido, mas não foi possível atualizar o estado local: %1").arg(saveError));
        return false;
    }
    finish(true, QStringLiteral("Plano original restaurado"), QStringLiteral("O plano de energia que estava ativo antes do VYTRIX foi reativado e o plano VYTRIX Jogo foi removido."));
    return true;
#endif
}


bool SystemOperations::restoreAllManagedChanges()
{
    if (m_serviceClient && m_serviceClient->connected()) {
        QString error;
        if (!m_serviceClient->restoreAll(&error)) {
            finish(false, QStringLiteral("Restore Center"), error);
            return false;
        }
        // Depois de repor o ledger SYSTEM, valida também snapshots locais criados
        // antes da instalação do serviço. Nunca os apaga sem confirmar os valores.
        const QStringList serviceIds = m_state.value(QStringLiteral("services")).toObject().keys();
        const QStringList taskIds = m_state.value(QStringLiteral("tasks")).toObject().keys();
        bool success = true;
        for (const QString &id : serviceIds) success = restoreService(id) && success;
        for (const QString &id : taskIds) success = restoreScheduledTask(id) && success;
        if (!success) {
            finish(false, QStringLiteral("Restauro parcial"), QStringLiteral("O ledger do serviço foi restaurado, mas existem snapshots locais antigos que não puderam ser confirmados. Foram mantidos para nova tentativa; executa o VYTRIX como administrador se forem anteriores à instalação do serviço."));
            return false;
        }
        if (!restorePowerPlan()) return false;
        finish(true, QStringLiteral("Restore Center"), QStringLiteral("Serviços, tarefas e plano de energia foram restaurados e verificados."));
        return true;
    }
    const auto serviceIds = m_state.value(QStringLiteral("services")).toObject().keys();
    const auto taskIds = m_state.value(QStringLiteral("tasks")).toObject().keys();
    if (serviceIds.isEmpty() && taskIds.isEmpty()) return restorePowerPlan();
    if (!isAdmin()) {
        finish(false, QStringLiteral("Serviço VYTRIX necessário"), QStringLiteral("Reinicia a preparação de restauro com permissões de administrador para repor serviços e tarefas."));
        return false;
    }
    bool success = true;
    for (const QString &id : serviceIds) success = restoreService(id) && success;
    for (const QString &id : taskIds) success = restoreScheduledTask(id) && success;
    if (!success) return false;
    return restorePowerPlan();
}


bool SystemOperations::restoreAllManagedChanges(QString *error)
{
    const bool success = restoreAllManagedChanges();
    if (!success && error) *error = QStringLiteral("Não foi possível restaurar todas as alterações de serviços, tarefas e energia. Consulta o estado do Sistema e os snapshots mantidos.");
    return success;
}
