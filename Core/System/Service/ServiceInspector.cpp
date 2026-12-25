#ifdef _WIN32

#include "ServiceInspector.h"

#include <devguid.h>
#include <lm.h>
#include <setupapi.h>
#include <versionhelpers.h>
#include <winsvc.h>

#include <algorithm>
#include <cwchar>
#include <memory>

#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "setupapi.lib")
#pragma comment(lib, "netapi32.lib")

#ifndef SERVICE_USER_SERVICE
#define SERVICE_USER_SERVICE 0x00000040
#endif
#ifndef SERVICE_USERSERVICE_INSTANCE
#define SERVICE_USERSERVICE_INSTANCE 0x00000080
#endif
#ifndef SERVICE_CONFIG_TRIGGER_INFO
#define SERVICE_CONFIG_TRIGGER_INFO 8
#endif

namespace vytrix::service::scm {
namespace {

// Só o contador interessa; o layout inicial coincide com SERVICE_TRIGGER_INFO do SDK.
struct TriggerInfoHeader {
    DWORD cTriggers;
    void *pTriggers;
    BYTE *pReserved;
};

class ScHandle final {
public:
    explicit ScHandle(SC_HANDLE h = nullptr) : h_(h) {}
    ~ScHandle() { if (h_) CloseServiceHandle(h_); }
    ScHandle(const ScHandle &) = delete;
    ScHandle &operator=(const ScHandle &) = delete;
    SC_HANDLE get() const { return h_; }
    explicit operator bool() const { return h_ != nullptr; }
private:
    SC_HANDLE h_;
};

bool equalsNoCaseW(const std::wstring &a, const std::wstring &b)
{
    return a.size() == b.size() && _wcsicmp(a.c_str(), b.c_str()) == 0;
}

std::wstring windowsDirectory()
{
    wchar_t buffer[MAX_PATH]{};
    const UINT n = GetSystemWindowsDirectoryW(buffer, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return {};
    std::wstring dir(buffer, n);
    if (!dir.empty() && dir.back() != L'\\') dir.push_back(L'\\');
    return dir;
}

// Extrai o executável de "C:\x\y.exe -k grupo" ou "\"C:\x y\z.exe\" args".
std::wstring executableOf(const std::wstring &commandLine)
{
    std::wstring text = commandLine;
    while (!text.empty() && text.front() == L' ') text.erase(text.begin());
    std::wstring exe;
    if (!text.empty() && text.front() == L'"') {
        const std::size_t end = text.find(L'"', 1);
        exe = end == std::wstring::npos ? text.substr(1) : text.substr(1, end - 1);
    } else {
        std::wstring lowered = text;
        std::transform(lowered.begin(), lowered.end(), lowered.begin(), ::towlower);
        const std::size_t dot = lowered.find(L".exe");
        exe = dot != std::wstring::npos ? text.substr(0, dot + 4) : text.substr(0, text.find(L' '));
    }
    wchar_t expanded[MAX_PATH * 2]{};
    const DWORD n = ExpandEnvironmentStringsW(exe.c_str(), expanded, static_cast<DWORD>(std::size(expanded)));
    return n > 0 && n <= std::size(expanded) ? std::wstring(expanded) : exe;
}

bool underWindowsDirectory(const std::wstring &path)
{
    const std::wstring windir = windowsDirectory();
    if (windir.empty() || path.size() <= windir.size()) return false;
    if (_wcsnicmp(path.c_str(), windir.c_str(), windir.size()) != 0) return false;
    return path.find(L"..") == std::wstring::npos;
}

bool deviceClassPresent(const GUID &guid, const wchar_t *excludeEnumeratorPrefix, bool &probeOk)
{
    HDEVINFO set = SetupDiGetClassDevsW(&guid, nullptr, nullptr, DIGCF_PRESENT);
    if (set == INVALID_HANDLE_VALUE) { probeOk = false; return false; }
    bool found = false;
    SP_DEVINFO_DATA data{};
    data.cbSize = sizeof(data);
    for (DWORD i = 0; SetupDiEnumDeviceInfo(set, i, &data); ++i) {
        if (!excludeEnumeratorPrefix) { found = true; break; }
        wchar_t enumerator[128]{};
        if (SetupDiGetDeviceRegistryPropertyW(set, &data, SPDRP_ENUMERATOR_NAME, nullptr,
                reinterpret_cast<PBYTE>(enumerator), sizeof(enumerator), nullptr)) {
            if (_wcsnicmp(enumerator, excludeEnumeratorPrefix, wcslen(excludeEnumeratorPrefix)) != 0) { found = true; break; }
        } else {
            found = true; // sem enumerador legível: assume presente (conservador)
            break;
        }
    }
    SetupDiDestroyDeviceInfoList(set);
    return found;
}

bool directoryHasEntries(const std::wstring &directory)
{
    WIN32_FIND_DATAW data{};
    HANDLE find = FindFirstFileW((directory + L"\\*").c_str(), &data);
    if (find == INVALID_HANDLE_VALUE) return false;
    bool any = false;
    do {
        if (wcscmp(data.cFileName, L".") != 0 && wcscmp(data.cFileName, L"..") != 0) { any = true; break; }
    } while (FindNextFileW(find, &data));
    FindClose(find);
    return any;
}

} // namespace

std::wstring widen(const std::u16string &text)
{
    return std::wstring(reinterpret_cast<const wchar_t *>(text.data()), text.size());
}

std::u16string narrow16(const std::wstring &text)
{
    return std::u16string(reinterpret_cast<const char16_t *>(text.data()), text.size());
}

std::string utf8(const std::wstring &text)
{
    if (text.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string out(static_cast<std::size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), n, nullptr, nullptr);
    return out;
}

std::wstring fromUtf8(const std::string &text)
{
    if (text.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    if (n <= 0) return {};
    std::wstring out(static_cast<std::size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), n);
    return out;
}

DWORD enumerateNames(std::vector<std::wstring> &names)
{
    names.clear();
    ScHandle manager(OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT | SC_MANAGER_ENUMERATE_SERVICE));
    if (!manager) return GetLastError();
    DWORD resume = 0;
    std::vector<BYTE> buffer(64 * 1024);
    for (;;) {
        DWORD needed = 0, returned = 0;
        const BOOL ok = EnumServicesStatusExW(manager.get(), SC_ENUM_PROCESS_INFO,
            SERVICE_WIN32 | SERVICE_USER_SERVICE | SERVICE_USERSERVICE_INSTANCE, SERVICE_STATE_ALL,
            buffer.data(), static_cast<DWORD>(buffer.size()), &needed, &returned, &resume, nullptr);
        const DWORD error = ok ? ERROR_SUCCESS : GetLastError();
        if (!ok && error != ERROR_MORE_DATA) return error;
        const auto *items = reinterpret_cast<const ENUM_SERVICE_STATUS_PROCESSW *>(buffer.data());
        for (DWORD i = 0; i < returned; ++i) names.emplace_back(items[i].lpServiceName);
        if (ok) break;
        if (needed > buffer.size()) buffer.resize(needed);
    }
    return ERROR_SUCCESS;
}

DWORD canonicalName(const std::wstring &requested, std::wstring &canonical)
{
    std::vector<std::wstring> names;
    const DWORD error = enumerateNames(names);
    if (error != ERROR_SUCCESS) return error;
    for (const std::wstring &candidate : names) {
        if (equalsNoCaseW(candidate, requested)) { canonical = candidate; return ERROR_SUCCESS; }
    }
    return ERROR_SERVICE_DOES_NOT_EXIST;
}

DWORD inspect(const std::wstring &name, ServiceFacts &facts)
{
    facts = ServiceFacts{};
    facts.name = utf8(name);
    facts.infoComplete = false;
    facts.triggersKnown = false;
    facts.dependentsKnown = false;

    ScHandle manager(OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT));
    if (!manager) return GetLastError();
    ScHandle service(OpenServiceW(manager.get(), name.c_str(),
        SERVICE_QUERY_CONFIG | SERVICE_QUERY_STATUS | SERVICE_ENUMERATE_DEPENDENTS));
    if (!service) return GetLastError();

    DWORD needed = 0;
    QueryServiceConfigW(service.get(), nullptr, 0, &needed);
    if (GetLastError() != ERROR_INSUFFICIENT_BUFFER || needed == 0) return GetLastError();
    std::vector<BYTE> configBuffer(needed);
    auto *config = reinterpret_cast<QUERY_SERVICE_CONFIGW *>(configBuffer.data());
    if (!QueryServiceConfigW(service.get(), config, needed, &needed)) return GetLastError();

    facts.type = config->dwServiceType;
    facts.startType = config->dwStartType;
    facts.displayName = utf8(config->lpDisplayName ? config->lpDisplayName : L"");
    facts.account = utf8(config->lpServiceStartName ? config->lpServiceStartName : L"");
    const std::wstring commandLine = config->lpBinaryPathName ? config->lpBinaryPathName : L"";
    const std::wstring exe = executableOf(commandLine);
    facts.imagePath = utf8(exe);
    facts.microsoftBinary = underWindowsDirectory(exe);

    if (config->lpDependencies) {
        for (const wchar_t *p = config->lpDependencies; *p; p += wcslen(p) + 1) {
            if (*p == L'+') continue; // grupo de carregamento, não serviço
            facts.dependencies.push_back(utf8(p));
        }
    }

    SERVICE_STATUS_PROCESS status{};
    DWORD bytes = 0;
    if (!QueryServiceStatusEx(service.get(), SC_STATUS_PROCESS_INFO, reinterpret_cast<LPBYTE>(&status), sizeof(status), &bytes))
        return GetLastError();
    facts.state = status.dwCurrentState;

    SERVICE_DELAYED_AUTO_START_INFO delayed{};
    if (QueryServiceConfig2W(service.get(), SERVICE_CONFIG_DELAYED_AUTO_START_INFO,
                             reinterpret_cast<LPBYTE>(&delayed), sizeof(delayed), &bytes))
        facts.delayed = delayed.fDelayedAutostart ? 1u : 0u;

    {
        std::vector<BYTE> buffer(4096);
        for (int attempt = 0; attempt < 2; ++attempt) {
            if (QueryServiceConfig2W(service.get(), SERVICE_CONFIG_DESCRIPTION, buffer.data(),
                                     static_cast<DWORD>(buffer.size()), &bytes)) {
                const auto *d = reinterpret_cast<const SERVICE_DESCRIPTIONW *>(buffer.data());
                if (d->lpDescription) facts.description = utf8(d->lpDescription);
                break;
            }
            if (GetLastError() != ERROR_INSUFFICIENT_BUFFER) break;
            buffer.resize(bytes);
        }
    }

    {
        std::vector<BYTE> buffer(1024);
        for (int attempt = 0; attempt < 3; ++attempt) {
            if (QueryServiceConfig2W(service.get(), SERVICE_CONFIG_TRIGGER_INFO, buffer.data(),
                                     static_cast<DWORD>(buffer.size()), &bytes)) {
                const auto *t = reinterpret_cast<const TriggerInfoHeader *>(buffer.data());
                facts.triggerCount = t->cTriggers;
                facts.triggersKnown = true;
                break;
            }
            if (GetLastError() != ERROR_INSUFFICIENT_BUFFER) break;
            buffer.resize(bytes);
        }
    }

    {
        DWORD depNeeded = 0, depCount = 0;
        std::vector<BYTE> buffer(8192);
        bool ok = false;
        for (int attempt = 0; attempt < 3; ++attempt) {
            if (EnumDependentServicesW(service.get(), SERVICE_STATE_ALL,
                    reinterpret_cast<LPENUM_SERVICE_STATUSW>(buffer.data()),
                    static_cast<DWORD>(buffer.size()), &depNeeded, &depCount)) { ok = true; break; }
            if (GetLastError() != ERROR_MORE_DATA) break;
            buffer.resize(depNeeded);
        }
        if (ok) {
            facts.dependentsKnown = true;
            const auto *items = reinterpret_cast<const ENUM_SERVICE_STATUSW *>(buffer.data());
            for (DWORD i = 0; i < depCount; ++i) {
                DependentInfo info;
                info.name = utf8(items[i].lpServiceName);
                info.state = items[i].ServiceStatus.dwCurrentState;
                info.startType = kScStartAuto; // desconhecido = ativo (conservador)
                ScHandle dep(OpenServiceW(manager.get(), items[i].lpServiceName, SERVICE_QUERY_CONFIG));
                if (dep) {
                    DWORD n = 0;
                    QueryServiceConfigW(dep.get(), nullptr, 0, &n);
                    if (GetLastError() == ERROR_INSUFFICIENT_BUFFER && n > 0) {
                        std::vector<BYTE> cfg(n);
                        if (QueryServiceConfigW(dep.get(), reinterpret_cast<LPQUERY_SERVICE_CONFIGW>(cfg.data()), n, &n))
                            info.startType = reinterpret_cast<LPQUERY_SERVICE_CONFIGW>(cfg.data())->dwStartType;
                    }
                }
                facts.dependents.push_back(std::move(info));
            }
        }
    }

    facts.infoComplete = true;
    return ERROR_SUCCESS;
}

MachineContext collectContext()
{
    MachineContext ctx;
    bool ok = true;

    static const GUID bluetooth = {0xe0cbf06c, 0xcd8b, 0x4647, {0xbb, 0x8a, 0x26, 0x3b, 0x43, 0xf0, 0xf9, 0x74}};
    static const GUID smartCard = {0x50dd5230, 0xba8a, 0x11d1, {0xbf, 0x5d, 0x00, 0x00, 0xf8, 0x05, 0xf5, 0x30}};
    static const GUID biometric = {0x53d29ef7, 0x377c, 0x4d14, {0x86, 0x4b, 0xeb, 0x3a, 0x85, 0x76, 0x93, 0x59}};
    static const GUID imaging = {0x6bdd1fc6, 0x810f, 0x11d0, {0xbe, 0xc7, 0x08, 0x00, 0x2b, 0xe2, 0x09, 0x2f}};
    static const GUID camera = {0xca3e7ab9, 0xb4c3, 0x4ae6, {0x82, 0x51, 0x57, 0x9e, 0xf9, 0x33, 0x89, 0x0f}};
    static const GUID sensors = {0x5175d334, 0xc371, 0x4806, {0xb3, 0xba, 0x71, 0xfd, 0x53, 0xc9, 0x25, 0x8b}};
    static const GUID modem = {0x4d36e96d, 0xe325, 0x11ce, {0xbf, 0xc1, 0x08, 0x00, 0x2b, 0xe1, 0x03, 0x18}};

    // Rádio Bluetooth real: ignora o enumerador virtual "BTH*" e os dispositivos emparelhados.
    ctx.hasBluetoothRadio = deviceClassPresent(bluetooth, L"BTH", ok);
    ctx.hasSmartCardReader = deviceClassPresent(smartCard, nullptr, ok);
    ctx.hasBiometricDevice = deviceClassPresent(biometric, nullptr, ok);
    ctx.hasImagingDevice = deviceClassPresent(imaging, nullptr, ok) || deviceClassPresent(camera, nullptr, ok);
    ctx.hasSensors = deviceClassPresent(sensors, nullptr, ok);
    ctx.hasModem = deviceClassPresent(modem, nullptr, ok);

    SYSTEM_POWER_STATUS power{};
    if (GetSystemPowerStatus(&power)) {
        ctx.isPortable = power.BatteryFlag == 255 || (power.BatteryFlag & 128) == 0;
    } else {
        ctx.isPortable = true;
        ok = false;
    }

    LPWSTR joinName = nullptr;
    NETSETUP_JOIN_STATUS joinStatus = NetSetupUnknownStatus;
    if (NetGetJoinInformation(nullptr, &joinName, &joinStatus) == NERR_Success) {
        ctx.isDomainJoined = joinStatus == NetSetupDomainName;
        if (joinName) NetApiBufferFree(joinName);
    } else {
        ctx.isDomainJoined = true; // incerteza: trata como domínio (protege)
        ok = false;
    }

    ctx.isServerSku = IsWindowsServer();
    using RtlGetVersionFn = LONG(WINAPI *)(PRTL_OSVERSIONINFOW);
    if (HMODULE ntdll = GetModuleHandleW(L"ntdll.dll")) {
        if (auto fn = reinterpret_cast<RtlGetVersionFn>(GetProcAddress(ntdll, "RtlGetVersion"))) {
            RTL_OSVERSIONINFOW version{};
            version.dwOSVersionInfoSize = sizeof(version);
            if (fn(&version) == 0) ctx.windowsBuild = version.dwBuildNumber;
        }
    }

    // Funcionalidades detetadas em uso.
    wchar_t programData[MAX_PATH]{};
    const DWORD n = GetEnvironmentVariableW(L"ProgramData", programData, MAX_PATH);
    if (n > 0 && n < MAX_PATH && directoryHasEntries(std::wstring(programData) + L"\\Microsoft\\MapData"))
        ctx.inUse.push_back("mapsbroker");

    ctx.complete = ok;
    return ctx;
}

DWORD queryStart(const std::wstring &name, DWORD &startType, DWORD &delayed, DWORD &state)
{
    ScHandle manager(OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT));
    if (!manager) return GetLastError();
    ScHandle service(OpenServiceW(manager.get(), name.c_str(), SERVICE_QUERY_CONFIG | SERVICE_QUERY_STATUS));
    if (!service) return GetLastError();
    DWORD needed = 0;
    QueryServiceConfigW(service.get(), nullptr, 0, &needed);
    if (GetLastError() != ERROR_INSUFFICIENT_BUFFER || needed == 0) return GetLastError();
    std::vector<BYTE> buffer(needed);
    auto *config = reinterpret_cast<QUERY_SERVICE_CONFIGW *>(buffer.data());
    if (!QueryServiceConfigW(service.get(), config, needed, &needed)) return GetLastError();
    startType = config->dwStartType;
    delayed = 0;
    SERVICE_DELAYED_AUTO_START_INFO info{};
    DWORD bytes = 0;
    if (QueryServiceConfig2W(service.get(), SERVICE_CONFIG_DELAYED_AUTO_START_INFO,
                             reinterpret_cast<LPBYTE>(&info), sizeof(info), &bytes))
        delayed = info.fDelayedAutostart ? 1u : 0u;
    SERVICE_STATUS_PROCESS status{};
    if (!QueryServiceStatusEx(service.get(), SC_STATUS_PROCESS_INFO, reinterpret_cast<LPBYTE>(&status), sizeof(status), &bytes))
        return GetLastError();
    state = status.dwCurrentState;
    return ERROR_SUCCESS;
}

DWORD writeStart(const std::wstring &name, DWORD startType, DWORD delayed)
{
    ScHandle manager(OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT));
    if (!manager) return GetLastError();
    ScHandle service(OpenServiceW(manager.get(), name.c_str(), SERVICE_QUERY_CONFIG | SERVICE_CHANGE_CONFIG));
    if (!service) return GetLastError();
    // Só o tipo de arranque muda: triggers, conta, dependências e caminho ficam intactos.
    if (!ChangeServiceConfigW(service.get(), SERVICE_NO_CHANGE, startType, SERVICE_NO_CHANGE,
                              nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr))
        return GetLastError();
    if (startType == SERVICE_AUTO_START) {
        SERVICE_DELAYED_AUTO_START_INFO info{};
        info.fDelayedAutostart = delayed ? TRUE : FALSE;
        if (!ChangeServiceConfig2W(service.get(), SERVICE_CONFIG_DELAYED_AUTO_START_INFO, &info))
            return GetLastError();
    }
    return ERROR_SUCCESS;
}

DWORD stopService(const std::wstring &name, DWORD timeoutMs, bool &stopped)
{
    stopped = false;
    ScHandle manager(OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT));
    if (!manager) return GetLastError();
    ScHandle service(OpenServiceW(manager.get(), name.c_str(), SERVICE_STOP | SERVICE_QUERY_STATUS));
    if (!service) return GetLastError();
    SERVICE_STATUS_PROCESS status{};
    DWORD bytes = 0;
    if (!QueryServiceStatusEx(service.get(), SC_STATUS_PROCESS_INFO, reinterpret_cast<LPBYTE>(&status), sizeof(status), &bytes))
        return GetLastError();
    if (status.dwCurrentState == SERVICE_STOPPED) return ERROR_SUCCESS;
    if ((status.dwControlsAccepted & SERVICE_ACCEPT_STOP) == 0 && status.dwCurrentState != SERVICE_STOP_PENDING)
        return ERROR_INVALID_SERVICE_CONTROL;
    if (status.dwCurrentState != SERVICE_STOP_PENDING) {
        SERVICE_STATUS ignored{};
        if (!ControlService(service.get(), SERVICE_CONTROL_STOP, &ignored)) {
            const DWORD error = GetLastError();
            if (error == ERROR_SERVICE_NOT_ACTIVE) return ERROR_SUCCESS;
            return error;
        }
    }
    const ULONGLONG deadline = GetTickCount64() + timeoutMs;
    while (GetTickCount64() < deadline) {
        if (!QueryServiceStatusEx(service.get(), SC_STATUS_PROCESS_INFO, reinterpret_cast<LPBYTE>(&status), sizeof(status), &bytes))
            return GetLastError();
        if (status.dwCurrentState == SERVICE_STOPPED) { stopped = true; return ERROR_SUCCESS; }
        Sleep(std::clamp<DWORD>(status.dwWaitHint / 10, 100, 1000));
    }
    return ERROR_TIMEOUT;
}

DWORD startService(const std::wstring &name, DWORD timeoutMs)
{
    ScHandle manager(OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT));
    if (!manager) return GetLastError();
    ScHandle service(OpenServiceW(manager.get(), name.c_str(), SERVICE_START | SERVICE_QUERY_STATUS));
    if (!service) return GetLastError();
    if (!StartServiceW(service.get(), 0, nullptr)) {
        const DWORD error = GetLastError();
        if (error != ERROR_SERVICE_ALREADY_RUNNING) return error;
        return ERROR_SUCCESS;
    }
    const ULONGLONG deadline = GetTickCount64() + timeoutMs;
    SERVICE_STATUS_PROCESS status{};
    DWORD bytes = 0;
    while (GetTickCount64() < deadline) {
        if (!QueryServiceStatusEx(service.get(), SC_STATUS_PROCESS_INFO, reinterpret_cast<LPBYTE>(&status), sizeof(status), &bytes))
            return GetLastError();
        if (status.dwCurrentState == SERVICE_RUNNING) return ERROR_SUCCESS;
        if (status.dwCurrentState == SERVICE_STOPPED) return ERROR_SERVICE_SPECIFIC_ERROR;
        Sleep(200);
    }
    return ERROR_TIMEOUT;
}

} // namespace vytrix::service::scm

#endif
