#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winsvc.h>
#include <sddl.h>
#include <wtsapi32.h>
#include <shellapi.h>
#include <shlobj.h>
#include <objbase.h>

#include "ServiceEngine.h"
#include "../Core/System/Service/ServiceProtocol.h"

#include <string>
#include <vector>
#include <cstring>
#include <cstdint>
#include <iterator>

#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "wtsapi32.lib")
#pragma comment(lib, "shell32.lib")

namespace {
using namespace vytrix::service;
SERVICE_STATUS_HANDLE g_statusHandle = nullptr;
SERVICE_STATUS g_status{};
DWORD g_serviceCheckpoint = 0;
HANDLE g_stopEvent = nullptr;
ServiceEngine g_engine;
SRWLOCK g_engineLock = SRWLOCK_INIT;

void report(WORD type, const wchar_t *message)
{
    HANDLE source = RegisterEventSourceW(nullptr, L"VYTRIXService");
    if (!source) return;
    LPCWSTR lines[1] = {message};
    ReportEventW(source, type, 0, 1001, nullptr, 1, 0, lines, nullptr);
    DeregisterEventSource(source);
}

void setStatus(DWORD state, DWORD win32Exit = NO_ERROR, DWORD waitHint = 0)
{
    g_status.dwServiceType = SERVICE_WIN32_OWN_PROCESS;
    g_status.dwCurrentState = state;
    g_status.dwWin32ExitCode = win32Exit;
    g_status.dwWaitHint = waitHint;
    g_status.dwControlsAccepted = state == SERVICE_RUNNING
        ? SERVICE_ACCEPT_STOP | SERVICE_ACCEPT_SHUTDOWN | SERVICE_ACCEPT_SESSIONCHANGE
        : 0;
    if (state == SERVICE_START_PENDING || state == SERVICE_STOP_PENDING)
        ++g_serviceCheckpoint;
    else
        g_serviceCheckpoint = 0;
    g_status.dwCheckPoint = g_serviceCheckpoint;
    if (g_statusHandle) SetServiceStatus(g_statusHandle, &g_status);
}

bool interactiveCaller()
{
    HANDLE token = nullptr;
    if (!OpenThreadToken(GetCurrentThread(), TOKEN_QUERY, TRUE, &token)) return false;
    BYTE sidBuffer[SECURITY_MAX_SID_SIZE]{};
    DWORD sidSize = sizeof(sidBuffer);
    PSID interactiveSid = sidBuffer;
    const bool made = CreateWellKnownSid(WinInteractiveSid, nullptr, interactiveSid, &sidSize) == TRUE;
    BOOL member = FALSE;
    const bool valid = made && CheckTokenMembership(token, interactiveSid, &member) && member;
    CloseHandle(token);
    return valid;
}

bool waitOverlapped(HANDLE pipe, OVERLAPPED &operation, DWORD &transferred, DWORD timeoutMs)
{
    HANDLE waits[2] = {operation.hEvent, g_stopEvent};
    const DWORD wait = WaitForMultipleObjects(2, waits, FALSE, timeoutMs);
    if (wait != WAIT_OBJECT_0) {
        CancelIoEx(pipe, &operation);
        WaitForSingleObject(operation.hEvent, INFINITE);
        DWORD ignored = 0;
        GetOverlappedResult(pipe, &operation, &ignored, FALSE);
        return false;
    }
    return GetOverlappedResult(pipe, &operation, &transferred, FALSE) == TRUE;
}

bool connectPipe(HANDLE pipe)
{
    OVERLAPPED operation{};
    operation.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!operation.hEvent) return false;
    const BOOL connected = ConnectNamedPipe(pipe, &operation);
    if (connected) {
        CloseHandle(operation.hEvent);
        return true;
    }
    const DWORD error = GetLastError();
    if (error == ERROR_PIPE_CONNECTED) {
        SetEvent(operation.hEvent);
        CloseHandle(operation.hEvent);
        return true;
    }
    DWORD transferred = 0;
    const bool success = error == ERROR_IO_PENDING && waitOverlapped(pipe, operation, transferred, 5000);
    CloseHandle(operation.hEvent);
    return success;
}

bool transferPipe(HANDLE pipe, bool write, void *buffer, DWORD bytes, DWORD timeoutMs = 5000)
{
    OVERLAPPED operation{};
    operation.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!operation.hEvent) return false;
    DWORD transferred = 0;
    const BOOL immediate = write
        ? WriteFile(pipe, buffer, bytes, &transferred, &operation)
        : ReadFile(pipe, buffer, bytes, &transferred, &operation);
    bool success = false;
    if (immediate == TRUE)
        success = GetOverlappedResult(pipe, &operation, &transferred, FALSE) == TRUE;
    else if (GetLastError() == ERROR_IO_PENDING)
        success = waitOverlapped(pipe, operation, transferred, timeoutMs);
    CloseHandle(operation.hEvent);
    return success && transferred == bytes;
}

bool pipeRequest(HANDLE pipe)
{
    if (!connectPipe(pipe)) {
        DisconnectNamedPipe(pipe);
        return false;
    }

    ULONG clientPid = 0;
    DWORD sessionId = 0;
    if (!GetNamedPipeClientProcessId(pipe, &clientPid) || clientPid == 0 ||
        !ProcessIdToSessionId(clientPid, &sessionId) || sessionId == 0) {
        DisconnectNamedPipe(pipe);
        return false;
    }

    Request request{};
    Response response{};
    if (!transferPipe(pipe, false, &request, sizeof(request)) || !ImpersonateNamedPipeClient(pipe)) {
        response.status = 1;
        response.win32Error = ERROR_ACCESS_DENIED;
        const char message[] = "Pedido recusado: cliente, tempo limite ou tamanho invalido.";
        memcpy(response.message, message, sizeof(message));
    } else {
        const bool allowedUser = interactiveCaller();
        RevertToSelf();
        if (!allowedUser || !validate(request)) {
            response.status = 1;
            response.win32Error = ERROR_ACCESS_DENIED;
            const char message[] = "Pedido recusado pela politica de seguranca.";
            memcpy(response.message, message, sizeof(message));
        } else {
            AcquireSRWLockExclusive(&g_engineLock);
            g_engine.execute(request, response);
            ReleaseSRWLockExclusive(&g_engineLock);
        }
    }

    // O cliente confirma que já leu a resposta. Isto evita FlushFileBuffers
    // (que permitiria a um cliente local bloquear indefinidamente o serviço).
    const bool written = transferPipe(pipe, true, &response, sizeof(response));
    std::uint32_t acknowledgement = 0;
    const bool acknowledged = written && transferPipe(pipe, false, &acknowledgement,
        sizeof(acknowledgement), 1500) && acknowledgement == kPipeAckMagic;
    DisconnectNamedPipe(pipe);
    return acknowledged;
}

std::wstring executableDirectory()
{
    wchar_t path[MAX_PATH * 4]{};
    const DWORD chars = GetModuleFileNameW(nullptr, path, static_cast<DWORD>(std::size(path)));
    if (chars == 0 || chars >= std::size(path)) return {};
    std::wstring result(path, chars);
    const std::size_t slash = result.find_last_of(L"\\/");
    return slash == std::wstring::npos ? std::wstring{} : result.substr(0, slash);
}

bool runRecoveryProcess()
{
    const std::wstring directory = executableDirectory();
    if (directory.empty()) return false;
    const std::wstring exe = directory + L"\\VytrixRecovery.exe";
    if (GetFileAttributesW(exe.c_str()) == INVALID_FILE_ATTRIBUTES) return false;
    std::wstring command = L"\"" + exe + L"\" --recover";
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, FALSE,
                        CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT, nullptr,
                        directory.c_str(), &startup, &process)) return false;
    CloseHandle(process.hThread);
    DWORD wait = WAIT_TIMEOUT;
    DWORD elapsed = 0;
    while (elapsed < 180000) {
        wait = WaitForSingleObject(process.hProcess, 10000);
        if (wait != WAIT_TIMEOUT) break;
        elapsed += 10000;
        setStatus(SERVICE_START_PENDING, NO_ERROR, 15000);
    }
    DWORD exitCode = 1;
    if (wait == WAIT_OBJECT_0) GetExitCodeProcess(process.hProcess, &exitCode);
    else if (wait == WAIT_TIMEOUT) TerminateProcess(process.hProcess, ERROR_TIMEOUT);
    CloseHandle(process.hProcess);
    return wait == WAIT_OBJECT_0 && exitCode == 0;
}

void servePipe()
{
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(
            L"D:P(A;;GA;;;SY)(A;;GA;;;BA)(A;;GRGW;;;IU)",
            SDDL_REVISION_1, &descriptor, nullptr)) {
        report(EVENTLOG_ERROR_TYPE, L"Nao foi possivel criar a ACL do pipe local.");
        return;
    }
    SECURITY_ATTRIBUTES attributes{};
    attributes.nLength = sizeof(attributes);
    attributes.lpSecurityDescriptor = descriptor;
    attributes.bInheritHandle = FALSE;

    while (WaitForSingleObject(g_stopEvent, 0) != WAIT_OBJECT_0) {
        HANDLE pipe = CreateNamedPipeW(
            kPipeName, PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED,
            PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS,
            PIPE_UNLIMITED_INSTANCES, sizeof(Response), sizeof(Request), 5000, &attributes);
        if (pipe == INVALID_HANDLE_VALUE) {
            report(EVENTLOG_ERROR_TYPE, L"Falha ao criar o pipe local do VYTRIX.");
            break;
        }
        if (WaitForSingleObject(g_stopEvent, 0) != WAIT_OBJECT_0)
            pipeRequest(pipe);
        CloseHandle(pipe);
    }
    LocalFree(descriptor);
}


bool hasActiveInteractiveSession()
{
    PWTS_SESSION_INFOW sessions = nullptr;
    DWORD count = 0;
    if (!WTSEnumerateSessionsW(WTS_CURRENT_SERVER_HANDLE, 0, 1, &sessions, &count))
        return false;
    bool active = false;
    for (DWORD i = 0; i < count; ++i) {
        if (sessions[i].SessionId != 0 && sessions[i].State == WTSActive) {
            active = true;
            break;
        }
    }
    WTSFreeMemory(sessions);
    return active;
}

DWORD WINAPI serviceHandler(DWORD control, DWORD eventType, LPVOID eventData, LPVOID)
{
    if (control == SERVICE_CONTROL_STOP || control == SERVICE_CONTROL_SHUTDOWN) {
        AcquireSRWLockExclusive(&g_engineLock);
        g_engine.markBootHealthy(); // Uma paragem solicitada/ordenada não conta como arranque falhado.
        ReleaseSRWLockExclusive(&g_engineLock);
        setStatus(SERVICE_STOP_PENDING, NO_ERROR, 5000);
        if (g_stopEvent) SetEvent(g_stopEvent);
    } else if (control == SERVICE_CONTROL_SESSIONCHANGE && eventType == WTS_SESSION_LOGON) {
        AcquireSRWLockExclusive(&g_engineLock);
        const bool healthy = g_engine.markBootHealthy();
        ReleaseSRWLockExclusive(&g_engineLock);
        if (healthy)
            report(EVENTLOG_INFORMATION_TYPE, L"Sessao interativa iniciada; watchdog marcou o arranque como saudavel.");
    } else if (control == SERVICE_CONTROL_INTERROGATE) {
        setStatus(g_status.dwCurrentState);
    }
    (void)eventData;
    return NO_ERROR;
}

void WINAPI serviceMain(DWORD, LPWSTR *)
{
    g_statusHandle = RegisterServiceCtrlHandlerExW(kServiceName, serviceHandler, nullptr);
    if (!g_statusHandle) return;
    setStatus(SERVICE_START_PENDING, NO_ERROR, 10000);
    g_stopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!g_stopEvent || !g_engine.initialize()) {
        report(EVENTLOG_ERROR_TYPE, L"O servico VYTRIX nao iniciou: estado protegido indisponivel.");
        setStatus(SERVICE_STOPPED, ERROR_INVALID_DATA);
        if (g_stopEvent) CloseHandle(g_stopEvent);
        g_stopEvent = nullptr;
        return;
    }

    bool recoveryRequired = false;
    if (!g_engine.beginBootCycle(recoveryRequired)) {
        setStatus(SERVICE_STOPPED, ERROR_WRITE_FAULT);
        CloseHandle(g_stopEvent);
        g_stopEvent = nullptr;
        return;
    }
    if (recoveryRequired) {
        setStatus(SERVICE_START_PENDING, NO_ERROR, 15000);
        report(EVENTLOG_WARNING_TYPE, L"Dois arranques consecutivos sem sessao interativa saudavel. A iniciar Recovery.");
        bool recovered = runRecoveryProcess();
        // O processo Recovery actualiza o ledger partilhado; recarrega-o para não
        // sobrescrever o restauro com a cópia que o serviço tinha em memória.
        if (recovered) recovered = g_engine.initialize();
        if (!recovered) {
            g_engine.initialize();
            Response result{};
            recovered = g_engine.restoreAll(&result);
        }
        if (recovered) {
            g_engine.markBootHealthy();
            report(EVENTLOG_WARNING_TYPE, L"Recovery concluiu o restauro das alteracoes guardadas.");
        } else {
            report(EVENTLOG_ERROR_TYPE, L"Recovery nao conseguiu repor todas as alteracoes. Os snapshots permanecem guardados.");
        }
    }

    // Se o serviço iniciar depois do logon (por exemplo, após um restart do SCM),
    // recupera o sinal de saúde da sessão que já está activa.
    if (hasActiveInteractiveSession()) {
        AcquireSRWLockExclusive(&g_engineLock);
        g_engine.markBootHealthy();
        ReleaseSRWLockExclusive(&g_engineLock);
    }

    setStatus(SERVICE_RUNNING);
    servePipe();
    setStatus(SERVICE_STOPPED);
    CloseHandle(g_stopEvent);
    g_stopEvent = nullptr;
}

bool pipeClientTransfer(HANDLE pipe, bool write, void *buffer, DWORD bytes, DWORD timeoutMs)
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

bool requestServiceAction(Action action)
{
    if (!WaitNamedPipeW(kPipeName, 10000)) return false;
    HANDLE pipe = CreateFileW(kPipeName, GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                              OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
    if (pipe == INVALID_HANDLE_VALUE) return false;
    DWORD mode = PIPE_READMODE_MESSAGE;
    const bool modeSet = SetNamedPipeHandleState(pipe, &mode, nullptr, nullptr) == TRUE;
    Request request{};
    request.action = static_cast<std::uint32_t>(action);
    request.requestId = GetTickCount64();
    Response response{};
    bool success = modeSet && validate(request) &&
        pipeClientTransfer(pipe, true, &request, sizeof(request), 5000) &&
        pipeClientTransfer(pipe, false, &response, sizeof(response), 180000);
    if (success) {
        std::uint32_t acknowledgement = kPipeAckMagic;
        success = response.magic == kProtocolMagic && response.version == kProtocolVersion &&
                  response.status == 0 &&
                  pipeClientTransfer(pipe, true, &acknowledgement,
                                     sizeof(acknowledgement), 5000);
    }
    CloseHandle(pipe);
    return success;
}

bool isElevated()
{
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return false;
    TOKEN_ELEVATION elevation{};
    DWORD size = sizeof(elevation);
    const BOOL ok = GetTokenInformation(token, TokenElevation, &elevation, sizeof(elevation), &size);
    CloseHandle(token);
    return ok && elevation.TokenIsElevated;
}

class KnownFolderComScope final {
public:
    KnownFolderComScope() noexcept
        : result_(CoInitializeEx(nullptr, COINIT_MULTITHREADED)),
          ownsApartment_(SUCCEEDED(result_)) {}
    ~KnownFolderComScope()
    {
        if (ownsApartment_) CoUninitialize();
    }
    bool ready() const noexcept
    {
        return SUCCEEDED(result_) || result_ == RPC_E_CHANGED_MODE;
    }
private:
    HRESULT result_;
    bool ownsApartment_;
};

bool ensureProtectedInstallDirectory(std::wstring &directory)
{
    KnownFolderComScope com;
    if (!com.ready()) return false;

    PWSTR programFiles = nullptr;
    const HRESULT knownFolderResult = SHGetKnownFolderPath(FOLDERID_ProgramFiles, KF_FLAG_DEFAULT, nullptr, &programFiles);
    if (FAILED(knownFolderResult) || !programFiles) return false;
    directory = std::wstring(programFiles) + L"\\VYTRIX";
    CoTaskMemFree(programFiles);
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(
            L"D:P(A;OICI;FA;;;SY)(A;OICI;FA;;;BA)(A;OICI;GRGX;;;BU)",
            SDDL_REVISION_1, &descriptor, nullptr)) return false;
    SECURITY_ATTRIBUTES attributes{};
    attributes.nLength = sizeof(attributes);
    attributes.lpSecurityDescriptor = descriptor;
    attributes.bInheritHandle = FALSE;
    if (!CreateDirectoryW(directory.c_str(), &attributes) && GetLastError() != ERROR_ALREADY_EXISTS) {
        LocalFree(descriptor);
        return false;
    }
    const DWORD directoryAttributes = GetFileAttributesW(directory.c_str());
    if (directoryAttributes == INVALID_FILE_ATTRIBUTES ||
        (directoryAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0 ||
        (directoryAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
        LocalFree(descriptor);
        return false;
    }
    const BOOL secured = SetFileSecurityW(directory.c_str(), DACL_SECURITY_INFORMATION |
                                          PROTECTED_DACL_SECURITY_INFORMATION, descriptor);
    LocalFree(descriptor);
    return secured == TRUE;
}


bool samePath(const std::wstring &left, const std::wstring &right)
{
    wchar_t a[32768]{};
    wchar_t b[32768]{};
    const DWORD aLength = GetFullPathNameW(left.c_str(), static_cast<DWORD>(std::size(a)), a, nullptr);
    const DWORD bLength = GetFullPathNameW(right.c_str(), static_cast<DWORD>(std::size(b)), b, nullptr);
    return aLength > 0 && aLength < std::size(a) && bLength > 0 && bLength < std::size(b) &&
           CompareStringOrdinal(a, -1, b, -1, TRUE) == CSTR_EQUAL;
}

bool protectServiceBinary(const std::wstring &path)
{
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(
            L"D:P(A;;FA;;;SY)(A;;FA;;;BA)(A;;GRGX;;;BU)",
            SDDL_REVISION_1, &descriptor, nullptr)) return false;
    const BOOL secured = SetFileSecurityW(path.c_str(), DACL_SECURITY_INFORMATION |
                                         PROTECTED_DACL_SECURITY_INFORMATION, descriptor);
    LocalFree(descriptor);
    return secured == TRUE;
}

bool stopServiceForUpdate()
{
    // Pára o serviço durante uma actualização para libertar os executáveis em Program Files.
    // O ledger protegido não é tocado; o novo binário é iniciado pelo instalador no fim.
    if (!isElevated()) return false;
    SC_HANDLE manager = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (!manager) return false;
    SC_HANDLE service = OpenServiceW(manager, kServiceName, SERVICE_STOP | SERVICE_QUERY_STATUS);
    if (!service) {
        const DWORD error = GetLastError();
        CloseServiceHandle(manager);
        return error == ERROR_SERVICE_DOES_NOT_EXIST;
    }

    SERVICE_STATUS_PROCESS status{};
    DWORD needed = 0;
    if (!QueryServiceStatusEx(service, SC_STATUS_PROCESS_INFO,
                              reinterpret_cast<LPBYTE>(&status), sizeof(status), &needed)) {
        CloseServiceHandle(service);
        CloseServiceHandle(manager);
        return false;
    }
    if (status.dwCurrentState == SERVICE_STOPPED) {
        CloseServiceHandle(service);
        CloseServiceHandle(manager);
        return true;
    }

    if (status.dwCurrentState != SERVICE_STOP_PENDING) {
        SERVICE_STATUS ignored{};
        if (!ControlService(service, SERVICE_CONTROL_STOP, &ignored) &&
            GetLastError() != ERROR_SERVICE_NOT_ACTIVE) {
            CloseServiceHandle(service);
            CloseServiceHandle(manager);
            return false;
        }
    }

    bool stopped = false;
    for (int attempt = 0; attempt < 120; ++attempt) {
        if (!QueryServiceStatusEx(service, SC_STATUS_PROCESS_INFO,
                                  reinterpret_cast<LPBYTE>(&status), sizeof(status), &needed))
            break;
        if (status.dwCurrentState == SERVICE_STOPPED) { stopped = true; break; }
        Sleep(250);
    }
    CloseServiceHandle(service);
    CloseServiceHandle(manager);
    return stopped;
}

bool installService()
{
    if (!isElevated()) return false;
    const std::wstring sourceDirectory = executableDirectory();
    std::wstring installDirectory;
    if (sourceDirectory.empty() || !ensureProtectedInstallDirectory(installDirectory)) return false;
    const std::wstring sourceService = sourceDirectory + L"\\VytrixService.exe";
    const std::wstring sourceRecovery = sourceDirectory + L"\\VytrixRecovery.exe";
    const std::wstring servicePath = installDirectory + L"\\VytrixService.exe";
    const std::wstring recoveryPath = installDirectory + L"\\VytrixRecovery.exe";
    if (GetFileAttributesW(sourceService.c_str()) == INVALID_FILE_ATTRIBUTES ||
        GetFileAttributesW(sourceRecovery.c_str()) == INVALID_FILE_ATTRIBUTES) return false;

    SC_HANDLE manager = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT | SC_MANAGER_CREATE_SERVICE);
    if (!manager) return false;
    SC_HANDLE existing = OpenServiceW(manager, kServiceName, SERVICE_STOP | SERVICE_QUERY_STATUS);
    if (existing) {
        SERVICE_STATUS ignoredStatus{};
        ControlService(existing, SERVICE_CONTROL_STOP, &ignoredStatus);
        bool stopped = false;
        for (int attempt = 0; attempt < 40; ++attempt) {
            SERVICE_STATUS_PROCESS current{};
            DWORD bytes = 0;
            if (!QueryServiceStatusEx(existing, SC_STATUS_PROCESS_INFO, reinterpret_cast<LPBYTE>(&current), sizeof(current), &bytes))
                break;
            if (current.dwCurrentState == SERVICE_STOPPED) { stopped = true; break; }
            Sleep(250);
        }
        CloseServiceHandle(existing);
        if (!stopped) {
            CloseServiceHandle(manager);
            return false;
        }
    }
    if ((!samePath(sourceService, servicePath) && !CopyFileW(sourceService.c_str(), servicePath.c_str(), FALSE)) ||
        (!samePath(sourceRecovery, recoveryPath) && !CopyFileW(sourceRecovery.c_str(), recoveryPath.c_str(), FALSE)) ||
        !protectServiceBinary(servicePath) || !protectServiceBinary(recoveryPath)) {
        CloseServiceHandle(manager);
        return false;
    }
    const std::wstring binary = L"\"" + servicePath + L"\"";
    SC_HANDLE service = OpenServiceW(manager, kServiceName, SERVICE_CHANGE_CONFIG | SERVICE_QUERY_STATUS |
                                     SERVICE_START | SERVICE_STOP | DELETE | WRITE_DAC);
    if (service) {
        const BOOL changed = ChangeServiceConfigW(service, SERVICE_WIN32_OWN_PROCESS, SERVICE_AUTO_START,
            SERVICE_ERROR_NORMAL, binary.c_str(), nullptr, nullptr, nullptr, nullptr, nullptr, kServiceDisplayName);
        if (!changed) {
            CloseServiceHandle(service);
            CloseServiceHandle(manager);
            return false;
        }
    } else {
        service = CreateServiceW(manager, kServiceName, kServiceDisplayName,
            SERVICE_CHANGE_CONFIG | SERVICE_QUERY_STATUS | SERVICE_START | SERVICE_STOP | DELETE | WRITE_DAC,
            SERVICE_WIN32_OWN_PROCESS, SERVICE_AUTO_START, SERVICE_ERROR_NORMAL,
            binary.c_str(), nullptr, nullptr, nullptr, L"LocalSystem", nullptr);
        if (!service) { CloseServiceHandle(manager); return false; }
    }

    SERVICE_DESCRIPTIONW description{};
    description.lpDescription = const_cast<LPWSTR>(L"Servico local do VYTRIX para operacoes autorizadas, snapshots e recuperacao.");
    if (!ChangeServiceConfig2W(service, SERVICE_CONFIG_DESCRIPTION, &description)) {
        CloseServiceHandle(service);
        CloseServiceHandle(manager);
        return false;
    }

    SC_ACTION actions[3]{};
    for (auto &action : actions) { action.Type = SC_ACTION_RESTART; action.Delay = 10000; }
    SERVICE_FAILURE_ACTIONSW failure{};
    failure.dwResetPeriod = 86400;
    failure.cActions = 3;
    failure.lpsaActions = actions;
    if (!ChangeServiceConfig2W(service, SERVICE_CONFIG_FAILURE_ACTIONS, &failure)) {
        CloseServiceHandle(service);
        CloseServiceHandle(manager);
        return false;
    }

    PSECURITY_DESCRIPTOR serviceSd = nullptr;
    const bool descriptorCreated = ConvertStringSecurityDescriptorToSecurityDescriptorW(
        L"D:(A;;CCLCSWRPWPDTLOCRRC;;;SY)(A;;CCLCSWRPWPDTLOCRRC;;;BA)(A;;CCLC;;;IU)",
        SDDL_REVISION_1, &serviceSd, nullptr) == TRUE;
    const bool serviceSecured = descriptorCreated &&
        SetServiceObjectSecurity(service, DACL_SECURITY_INFORMATION, serviceSd) == TRUE;
    if (serviceSd) LocalFree(serviceSd);
    if (!serviceSecured) {
        CloseServiceHandle(service);
        CloseServiceHandle(manager);
        return false;
    }

    SERVICE_STATUS_PROCESS status{};
    DWORD needed = 0;
    if (!QueryServiceStatusEx(service, SC_STATUS_PROCESS_INFO, reinterpret_cast<LPBYTE>(&status), sizeof(status), &needed)) {
        CloseServiceHandle(service);
        CloseServiceHandle(manager);
        return false;
    }
    BOOL started = status.dwCurrentState == SERVICE_RUNNING;
    DWORD startError = ERROR_SUCCESS;
    if (!started && !StartServiceW(service, 0, nullptr)) {
        startError = GetLastError();
        started = startError == ERROR_SERVICE_ALREADY_RUNNING;
    }
    CloseServiceHandle(service);
    CloseServiceHandle(manager);
    if (!started) return false;
    return true;
}


bool serviceLedgerAbsentAndVerified()
{
    // Só permite remover o serviço ausente se for possível confirmar que não
    // existe ledger SYSTEM pendente em ProgramData.
    const HRESULT comResult = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const bool ownsCom = SUCCEEDED(comResult);
    if (FAILED(comResult) && comResult != RPC_E_CHANGED_MODE) return false;

    PWSTR programData = nullptr;
    const HRESULT folderResult = SHGetKnownFolderPath(FOLDERID_ProgramData, KF_FLAG_DEFAULT,
                                                       nullptr, &programData);
    if (FAILED(folderResult) || !programData) {
        if (ownsCom) CoUninitialize();
        return false;
    }

    const std::wstring ledger = std::wstring(programData) + L"\\VYTRIXService\\service-state.bin";
    CoTaskMemFree(programData);
    const DWORD attributes = GetFileAttributesW(ledger.c_str());
    const DWORD error = attributes == INVALID_FILE_ATTRIBUTES ? GetLastError() : NO_ERROR;
    if (ownsCom) CoUninitialize();

    if (attributes != INVALID_FILE_ATTRIBUTES) return false;
    return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
}

bool uninstallService()
{
    if (!isElevated()) return false;
    SC_HANDLE manager = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (!manager) return false;
    SC_HANDLE service = OpenServiceW(manager, kServiceName, SERVICE_START | SERVICE_STOP | DELETE | SERVICE_QUERY_STATUS);
    if (!service) {
        const DWORD error = GetLastError();
        CloseServiceHandle(manager);
        if (error != ERROR_SERVICE_DOES_NOT_EXIST) return false;
        return serviceLedgerAbsentAndVerified();
    }

    SERVICE_STATUS_PROCESS process{};
    DWORD needed = 0;
    if (!QueryServiceStatusEx(service, SC_STATUS_PROCESS_INFO, reinterpret_cast<LPBYTE>(&process), sizeof(process), &needed)) {
        CloseServiceHandle(service);
        CloseServiceHandle(manager);
        return false;
    }
    if (process.dwCurrentState == SERVICE_STOPPED && !StartServiceW(service, 0, nullptr) &&
        GetLastError() != ERROR_SERVICE_ALREADY_RUNNING) {
        CloseServiceHandle(service);
        CloseServiceHandle(manager);
        return false;
    }
    bool running = false;
    for (int attempt = 0; attempt < 80; ++attempt) {
        if (!QueryServiceStatusEx(service, SC_STATUS_PROCESS_INFO, reinterpret_cast<LPBYTE>(&process), sizeof(process), &needed))
            break;
        if (process.dwCurrentState == SERVICE_RUNNING) { running = true; break; }
        Sleep(250);
    }
    if (!running) {
        CloseServiceHandle(service);
        CloseServiceHandle(manager);
        return false;
    }

    // O ledger é restaurado pelo próprio serviço LocalSystem; não o reescrever
    // a partir do processo de instalação elevado do utilizador.
    if (!requestServiceAction(Action::RestoreAll) || !requestServiceAction(Action::MarkBootHealthy)) {
        CloseServiceHandle(service);
        CloseServiceHandle(manager);
        return false;
    }

    SERVICE_STATUS stopping{};
    ControlService(service, SERVICE_CONTROL_STOP, &stopping);
    bool stopped = false;
    for (int attempt = 0; attempt < 40; ++attempt) {
        SERVICE_STATUS_PROCESS process{};
        DWORD needed = 0;
        if (!QueryServiceStatusEx(service, SC_STATUS_PROCESS_INFO, reinterpret_cast<LPBYTE>(&process), sizeof(process), &needed))
            break;
        if (process.dwCurrentState == SERVICE_STOPPED) { stopped = true; break; }
        Sleep(250);
    }
    if (!stopped) {
        CloseServiceHandle(service);
        CloseServiceHandle(manager);
        return false;
    }

    const BOOL deleted = DeleteService(service);
    CloseServiceHandle(service);
    CloseServiceHandle(manager);
    if (!deleted) return false;

    std::wstring directory;
    if (ensureProtectedInstallDirectory(directory) && !samePath(executableDirectory(), directory)) {
        // Se a aplicação também vive na pasta de instalação, conserva os binários
        // adjacentes para permitir reinstalar o serviço sem reinstalar o VYTRIX.
        DeleteFileW((directory + L"\\VytrixRecovery.exe").c_str());
        DeleteFileW((directory + L"\\VytrixService.exe").c_str());
    }
    return true;
}

} // namespace

int wmain(int argc, wchar_t **argv)
{
    if (argc == 2 && _wcsicmp(argv[1], L"--stop-for-update") == 0) return stopServiceForUpdate() ? 0 : 1;
    if (argc == 2 && _wcsicmp(argv[1], L"--install") == 0) return installService() ? 0 : 1;
    if (argc == 2 && _wcsicmp(argv[1], L"--uninstall") == 0) return uninstallService() ? 0 : 1;
    if (argc != 1) return 2;
    SERVICE_TABLE_ENTRYW table[] = {
        { const_cast<LPWSTR>(kServiceName), serviceMain },
        { nullptr, nullptr }
    };
    return StartServiceCtrlDispatcherW(table) ? 0 : static_cast<int>(GetLastError());
}
