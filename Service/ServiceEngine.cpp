#include "ServiceEngine.h"
#include "../Core/System/Service/ServicePolicy.h"
#include "../Core/System/Service/ServiceClassifier.h"
#include "../Core/System/Service/ServiceInspector.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <sddl.h>
#include <shlobj.h>
#include <aclapi.h>
#include <winsvc.h>
#include <taskschd.h>
#include <objbase.h>
#include <oleauto.h>
#include <srrestoreptapi.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cwchar>
#include <iterator>
#include <cstring>
#include <string>
#include <vector>

#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "taskschd.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "oleaut32.lib")
#pragma comment(lib, "srclient.lib")

namespace vytrix::service {
namespace {
constexpr std::uint32_t kStateMagic = 0x53585656; // "VVXS"
constexpr std::uint32_t kStateVersion = 2;

// Layout exacto do ledger Fase 10. Permite actualizar o serviço sem perder
// snapshots de serviços/tarefas criados pela versão anterior.
#pragma pack(push, 1)
struct LegacyServiceSnapshotV1 {
    std::uint32_t valid;
    std::uint32_t id;
    std::uint32_t startType;
    std::uint32_t delayed;
};
struct LegacyTaskSnapshotV1 {
    std::uint32_t valid;
    std::uint32_t id;
    std::uint32_t enabled;
};
struct LegacyStateV1 {
    std::uint32_t magic;
    std::uint32_t version;
    std::uint32_t bytes;
    std::uint32_t pendingBoot;
    std::uint32_t failedBoots;
    std::uint32_t reserved;
    std::uint64_t bootKey;
    LegacyServiceSnapshotV1 services[7];
    LegacyTaskSnapshotV1 tasks[4];
};
#pragma pack(pop)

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

std::wstring statePath()
{
    KnownFolderComScope com;
    if (!com.ready()) return {};

    PWSTR programData = nullptr;
    const HRESULT result = SHGetKnownFolderPath(FOLDERID_ProgramData, KF_FLAG_DEFAULT, nullptr, &programData);
    if (FAILED(result) || !programData) return {};
    std::wstring path = std::wstring(programData) + L"\\VYTRIXService\\service-state.bin";
    CoTaskMemFree(programData);
    return path;
}

std::wstring parentDirectory(const std::wstring &path)
{
    const std::size_t slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? std::wstring{} : path.substr(0, slash);
}

bool secureDirectory(const std::wstring &path)
{
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(
            L"O:SYD:P(A;OICI;FA;;;SY)(A;OICI;FA;;;BA)", SDDL_REVISION_1, &descriptor, nullptr))
        return false;
    SECURITY_ATTRIBUTES attributes{};
    attributes.nLength = sizeof(attributes);
    attributes.lpSecurityDescriptor = descriptor;
    attributes.bInheritHandle = FALSE;
    if (!CreateDirectoryW(path.c_str(), &attributes) && GetLastError() != ERROR_ALREADY_EXISTS) {
        LocalFree(descriptor);
        return false;
    }
    const DWORD directoryAttributes = GetFileAttributesW(path.c_str());
    if (directoryAttributes == INVALID_FILE_ATTRIBUTES ||
        (directoryAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0 ||
        (directoryAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
        LocalFree(descriptor);
        return false;
    }
    PSID currentOwner = nullptr;
    PSECURITY_DESCRIPTOR currentDescriptor = nullptr;
    const DWORD ownerQuery = GetNamedSecurityInfoW(const_cast<LPWSTR>(path.c_str()), SE_FILE_OBJECT,
        OWNER_SECURITY_INFORMATION, &currentOwner, nullptr, nullptr, nullptr, &currentDescriptor);
    BYTE systemSidBuffer[SECURITY_MAX_SID_SIZE]{};
    DWORD systemSidLength = sizeof(systemSidBuffer);
    const bool systemSidReady = CreateWellKnownSid(WinLocalSystemSid, nullptr,
        systemSidBuffer, &systemSidLength) == TRUE;
    const bool ownerIsSystem = ownerQuery == ERROR_SUCCESS && systemSidReady &&
        currentOwner && EqualSid(currentOwner, systemSidBuffer) == TRUE;
    if (currentDescriptor) LocalFree(currentDescriptor);
    if (ownerQuery != ERROR_SUCCESS || !systemSidReady || !ownerIsSystem) {
        LocalFree(descriptor);
        return false;
    }
    const BOOL secured = SetFileSecurityW(path.c_str(), DACL_SECURITY_INFORMATION |
                                         PROTECTED_DACL_SECURITY_INFORMATION, descriptor);
    LocalFree(descriptor);
    return secured == TRUE;
}

bool writeProtectedFile(const std::wstring &path, const void *data, DWORD bytes)
{
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(
            L"O:SYD:P(A;;FA;;;SY)(A;;FA;;;BA)", SDDL_REVISION_1, &descriptor, nullptr))
        return false;
    SECURITY_ATTRIBUTES attributes{};
    attributes.nLength = sizeof(attributes);
    attributes.lpSecurityDescriptor = descriptor;
    attributes.bInheritHandle = FALSE;

    const std::wstring temporary = path + L".tmp";
    HANDLE file = CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, &attributes,
                              CREATE_ALWAYS, FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        LocalFree(descriptor);
        return false;
    }
    DWORD written = 0;
    const BOOL wrote = WriteFile(file, data, bytes, &written, nullptr);
    const BOOL flushed = wrote && written == bytes && FlushFileBuffers(file);
    CloseHandle(file);
    LocalFree(descriptor);
    if (!flushed) {
        DeleteFileW(temporary.c_str());
        return false;
    }
    if (!MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(temporary.c_str());
        return false;
    }
    return true;
}

bool readExact(HANDLE file, void *data, DWORD bytes)
{
    DWORD read = 0;
    return ReadFile(file, data, bytes, &read, nullptr) && read == bytes;
}

std::wstring ledgerPath()
{
    const std::wstring state = statePath();
    return state.empty() ? std::wstring{} : parentDirectory(state) + L"\\service-ledger.bin";
}

enum class FileRead { Ok, Missing, Invalid };

// Lê um ficheiro protegido: tem de ser regular, sem reparse point e pertencer ao SYSTEM.
FileRead readSecureFile(const std::wstring &path, std::size_t maxBytes, std::vector<std::uint8_t> &out)
{
    out.clear();
    const DWORD attributes = GetFileAttributesW(path.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES)
        return GetLastError() == ERROR_FILE_NOT_FOUND ? FileRead::Missing : FileRead::Invalid;
    if ((attributes & FILE_ATTRIBUTE_DIRECTORY) != 0 || (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0)
        return FileRead::Invalid;

    PSID owner = nullptr;
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    const DWORD ownerQuery = GetNamedSecurityInfoW(const_cast<LPWSTR>(path.c_str()), SE_FILE_OBJECT,
        OWNER_SECURITY_INFORMATION, &owner, nullptr, nullptr, nullptr, &descriptor);
    BYTE systemSid[SECURITY_MAX_SID_SIZE]{};
    DWORD systemSidLength = sizeof(systemSid);
    const bool sidReady = CreateWellKnownSid(WinLocalSystemSid, nullptr, systemSid, &systemSidLength) == TRUE;
    const bool ownedBySystem = ownerQuery == ERROR_SUCCESS && sidReady && owner && EqualSid(owner, systemSid) == TRUE;
    if (descriptor) LocalFree(descriptor);
    if (!ownedBySystem) return FileRead::Invalid;

    PSECURITY_DESCRIPTOR acl = nullptr;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(
            L"D:P(A;;FA;;;SY)(A;;FA;;;BA)", SDDL_REVISION_1, &acl, nullptr)) return FileRead::Invalid;
    const BOOL secured = SetFileSecurityW(path.c_str(), DACL_SECURITY_INFORMATION |
                                          PROTECTED_DACL_SECURITY_INFORMATION, acl);
    LocalFree(acl);
    if (!secured) return FileRead::Invalid;

    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                              FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (file == INVALID_HANDLE_VALUE) return FileRead::Invalid;
    LARGE_INTEGER size{};
    BY_HANDLE_FILE_INFORMATION info{};
    const bool regular = GetFileInformationByHandle(file, &info) == TRUE &&
                         (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0 &&
                         (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) == 0;
    const bool sizeOk = regular && GetFileSizeEx(file, &size) && size.QuadPart > 0 &&
                        static_cast<unsigned long long>(size.QuadPart) <= maxBytes;
    if (sizeOk) out.resize(static_cast<std::size_t>(size.QuadPart));
    const bool readOk = sizeOk && readExact(file, out.data(), static_cast<DWORD>(out.size()));
    CloseHandle(file);
    if (!readOk) { out.clear(); return FileRead::Invalid; }
    return FileRead::Ok;
}

std::uint64_t nowFileTime()
{
    FILETIME ft{};
    GetSystemTimeAsFileTime(&ft);
    return (static_cast<std::uint64_t>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
}

DWORD queryService(const wchar_t *name, DWORD &startType, DWORD &delayed)
{
    SC_HANDLE manager = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (!manager) return GetLastError();
    SC_HANDLE service = OpenServiceW(manager, name, SERVICE_QUERY_CONFIG);
    if (!service) {
        const DWORD error = GetLastError();
        CloseServiceHandle(manager);
        return error;
    }
    DWORD needed = 0;
    QueryServiceConfigW(service, nullptr, 0, &needed);
    if (GetLastError() != ERROR_INSUFFICIENT_BUFFER || needed == 0) {
        const DWORD error = GetLastError();
        CloseServiceHandle(service);
        CloseServiceHandle(manager);
        return error;
    }
    std::vector<BYTE> buffer(needed);
    auto *config = reinterpret_cast<QUERY_SERVICE_CONFIGW *>(buffer.data());
    if (!QueryServiceConfigW(service, config, needed, &needed)) {
        const DWORD error = GetLastError();
        CloseServiceHandle(service);
        CloseServiceHandle(manager);
        return error;
    }
    startType = config->dwStartType;
    delayed = 0;
    SERVICE_DELAYED_AUTO_START_INFO delayedInfo{};
    DWORD returned = 0;
    if (QueryServiceConfig2W(service, SERVICE_CONFIG_DELAYED_AUTO_START_INFO,
                             reinterpret_cast<LPBYTE>(&delayedInfo), sizeof(delayedInfo), &returned))
        delayed = delayedInfo.fDelayedAutostart ? 1u : 0u;
    CloseServiceHandle(service);
    CloseServiceHandle(manager);
    return ERROR_SUCCESS;
}

DWORD writeService(const wchar_t *name, DWORD startType, DWORD delayed)
{
    SC_HANDLE manager = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (!manager) return GetLastError();
    SC_HANDLE service = OpenServiceW(manager, name, SERVICE_QUERY_CONFIG | SERVICE_CHANGE_CONFIG);
    if (!service) {
        const DWORD error = GetLastError();
        CloseServiceHandle(manager);
        return error;
    }
    if (!ChangeServiceConfigW(service, SERVICE_NO_CHANGE, startType, SERVICE_NO_CHANGE,
                              nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr)) {
        const DWORD error = GetLastError();
        CloseServiceHandle(service);
        CloseServiceHandle(manager);
        return error;
    }
    if (startType == SERVICE_AUTO_START) {
        SERVICE_DELAYED_AUTO_START_INFO info{};
        info.fDelayedAutostart = delayed ? TRUE : FALSE;
        if (!ChangeServiceConfig2W(service, SERVICE_CONFIG_DELAYED_AUTO_START_INFO, &info)) {
            const DWORD error = GetLastError();
            CloseServiceHandle(service);
            CloseServiceHandle(manager);
            return error;
        }
    }
    CloseServiceHandle(service);
    CloseServiceHandle(manager);
    return ERROR_SUCCESS;
}

class ComScope final {
public:
    ComScope() : hr_(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)) {}
    ~ComScope() { if (SUCCEEDED(hr_)) CoUninitialize(); }
    bool ok() const { return SUCCEEDED(hr_) || hr_ == RPC_E_CHANGED_MODE; }
    HRESULT result() const { return hr_; }
private:
    HRESULT hr_;
};

template <typename T> class ComPtr final {
public:
    ~ComPtr() { if (ptr_) ptr_->Release(); }
    T **put() { if (ptr_) { ptr_->Release(); ptr_ = nullptr; } return &ptr_; }
    T *get() const { return ptr_; }
private:
    T *ptr_ = nullptr;
};

bool openTask(std::uint32_t id, ComScope &com, ComPtr<ITaskService> &service,
              ComPtr<ITaskFolder> &folder, ComPtr<IRegisteredTask> &task, DWORD &error)
{
    if (id >= kTasks.size() || !com.ok()) {
        error = ERROR_INVALID_PARAMETER;
        return false;
    }
    HRESULT hr = CoCreateInstance(CLSID_TaskScheduler, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_ITaskService, reinterpret_cast<void **>(service.put()));
    if (FAILED(hr)) { error = HRESULT_CODE(hr); return false; }
    VARIANT empty;
    VariantInit(&empty);
    hr = service.get()->Connect(empty, empty, empty, empty);
    if (FAILED(hr)) { error = HRESULT_CODE(hr); return false; }

    const std::wstring full = std::wstring(kTasks[id].path.begin(), kTasks[id].path.end());
    const std::size_t split = full.find_last_of(L'\\');
    if (split == std::wstring::npos || split + 1 >= full.size()) {
        error = ERROR_INVALID_NAME;
        return false;
    }
    const std::wstring folderPath = full.substr(0, split + 1);
    const std::wstring taskName = full.substr(split + 1);
    BSTR folderName = SysAllocString(folderPath.c_str());
    BSTR name = SysAllocString(taskName.c_str());
    if (!folderName || !name) {
        if (folderName) SysFreeString(folderName);
        if (name) SysFreeString(name);
        error = ERROR_OUTOFMEMORY;
        return false;
    }
    hr = service.get()->GetFolder(folderName, folder.put());
    SysFreeString(folderName);
    if (FAILED(hr)) { SysFreeString(name); error = HRESULT_CODE(hr); return false; }
    hr = folder.get()->GetTask(name, task.put());
    SysFreeString(name);
    if (FAILED(hr)) { error = HRESULT_CODE(hr); return false; }
    error = ERROR_SUCCESS;
    return true;
}

DWORD queryTask(std::uint32_t id, bool &enabled)
{
    ComScope com;
    ComPtr<ITaskService> service;
    ComPtr<ITaskFolder> folder;
    ComPtr<IRegisteredTask> task;
    DWORD error = ERROR_SUCCESS;
    if (!openTask(id, com, service, folder, task, error)) return error;
    VARIANT_BOOL value = VARIANT_FALSE;
    const HRESULT hr = task.get()->get_Enabled(&value);
    if (FAILED(hr)) return HRESULT_CODE(hr);
    enabled = value == VARIANT_TRUE;
    return ERROR_SUCCESS;
}

DWORD writeTask(std::uint32_t id, bool enabled)
{
    ComScope com;
    ComPtr<ITaskService> service;
    ComPtr<ITaskFolder> folder;
    ComPtr<IRegisteredTask> task;
    DWORD error = ERROR_SUCCESS;
    if (!openTask(id, com, service, folder, task, error)) return error;
    const HRESULT hr = task.get()->put_Enabled(enabled ? VARIANT_TRUE : VARIANT_FALSE);
    if (FAILED(hr)) return HRESULT_CODE(hr);
    bool actual = false;
    error = queryTask(id, actual);
    return error == ERROR_SUCCESS && actual == enabled ? ERROR_SUCCESS :
           (error == ERROR_SUCCESS ? ERROR_INVALID_STATE : error);
}

void reportEvent(WORD type, const wchar_t *message)
{
    HANDLE source = RegisterEventSourceW(nullptr, L"VYTRIXService");
    if (!source) return;
    LPCWSTR strings[1] = { message };
    ReportEventW(source, type, 0, 1000, nullptr, 1, 0, strings, nullptr);
    DeregisterEventSource(source);
}

} // namespace

std::uint64_t ServiceEngine::currentBootKey()
{
    FILETIME now{};
    GetSystemTimeAsFileTime(&now);
    ULARGE_INTEGER value{};
    value.LowPart = now.dwLowDateTime;
    value.HighPart = now.dwHighDateTime;
    const std::uint64_t uptime100ns = GetTickCount64() * 10000ull;
    return value.QuadPart > uptime100ns ? value.QuadPart - uptime100ns : 0;
}

bool ServiceEngine::initialize()
{
    stateReady_ = loadState();
    if (!stateReady_) {
        reportEvent(EVENTLOG_ERROR_TYPE, L"O ficheiro protegido de estado está inválido ou inacessível; as operações privilegiadas foram bloqueadas.");
        return false;
    }
    ledgerReady_ = loadLedger() && migrateLegacyServices();
    if (!ledgerReady_)
        reportEvent(EVENTLOG_ERROR_TYPE, L"O ledger protegido de serviços está inválido; as alterações a serviços foram bloqueadas e o ficheiro foi preservado.");
    return stateReady_;
}

bool ServiceEngine::loadState()
{
    const std::wstring path = statePath();
    if (path.empty()) return false;
    const std::wstring directory = parentDirectory(path);
    if (!secureDirectory(directory)) return false;

    const DWORD attributes = GetFileAttributesW(path.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES) {
        if (GetLastError() != ERROR_FILE_NOT_FOUND) return false;
        state_ = {};
        state_.magic = kStateMagic;
        state_.version = kStateVersion;
        state_.bytes = sizeof(State);
        return saveState();
    }
    if ((attributes & FILE_ATTRIBUTE_DIRECTORY) != 0 ||
        (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0) return false;

    PSID fileOwner = nullptr;
    PSECURITY_DESCRIPTOR fileDescriptor = nullptr;
    const DWORD ownerQuery = GetNamedSecurityInfoW(const_cast<LPWSTR>(path.c_str()), SE_FILE_OBJECT,
        OWNER_SECURITY_INFORMATION, &fileOwner, nullptr, nullptr, nullptr, &fileDescriptor);
    BYTE systemSidBuffer[SECURITY_MAX_SID_SIZE]{};
    DWORD systemSidLength = sizeof(systemSidBuffer);
    const bool systemSidReady = CreateWellKnownSid(WinLocalSystemSid, nullptr,
        systemSidBuffer, &systemSidLength) == TRUE;
    const bool fileOwnedBySystem = ownerQuery == ERROR_SUCCESS && systemSidReady &&
        fileOwner && EqualSid(fileOwner, systemSidBuffer) == TRUE;
    if (fileDescriptor) LocalFree(fileDescriptor);
    if (!fileOwnedBySystem) return false;

    PSECURITY_DESCRIPTOR fileAcl = nullptr;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(
            L"D:P(A;;FA;;;SY)(A;;FA;;;BA)", SDDL_REVISION_1, &fileAcl, nullptr)) return false;
    const BOOL aclSecured = SetFileSecurityW(path.c_str(), DACL_SECURITY_INFORMATION |
                                             PROTECTED_DACL_SECURITY_INFORMATION, fileAcl);
    LocalFree(fileAcl);
    if (!aclSecured) return false;

    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size{};
    BY_HANDLE_FILE_INFORMATION fileInfo{};
    const bool regularFile = GetFileInformationByHandle(file, &fileInfo) == TRUE &&
                             (fileInfo.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0 &&
                             (fileInfo.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) == 0;
    const bool sizeOk = regularFile && GetFileSizeEx(file, &size) && size.QuadPart > 0 &&
                        size.QuadPart <= 4096;
    std::vector<BYTE> bytes(sizeOk ? static_cast<std::size_t>(size.QuadPart) : 0);
    const bool readOk = sizeOk && readExact(file, bytes.data(), static_cast<DWORD>(bytes.size()));
    CloseHandle(file);
    if (!readOk) return false;

    const auto validateState = [](const State &candidate) {
        if (candidate.pendingBoot > 1 || candidate.failedBoots > 2 ||
            candidate.expertRestorePointReady > 1) return false;
        for (std::size_t i = 0; i < std::size(candidate.services); ++i) {
            const auto &snapshot = candidate.services[i];
            if (snapshot.valid > 1 || (snapshot.valid &&
                (snapshot.id != i ||
                 (snapshot.startType != SERVICE_AUTO_START && snapshot.startType != SERVICE_DEMAND_START &&
                  snapshot.startType != SERVICE_DISABLED) || snapshot.delayed > 1 ||
                 (snapshot.startType != SERVICE_AUTO_START && snapshot.delayed != 0)))) return false;
        }
        for (std::size_t i = 0; i < std::size(candidate.tasks); ++i) {
            const auto &snapshot = candidate.tasks[i];
            if (snapshot.valid > 1 || (snapshot.valid && (snapshot.id != i || snapshot.enabled > 1))) return false;
        }
        for (std::size_t i = 0; i < std::size(candidate.gamePerf); ++i) {
            const auto &snapshot = candidate.gamePerf[i];
            if (snapshot.valid > 1) return false;
            if (snapshot.valid && (snapshot.id != i || snapshot.executableKeyExisted > 1 ||
                snapshot.perfKeyExisted > 1 || snapshot.priorityValueExisted > 1 ||
                (snapshot.priorityValueExisted && snapshot.priorityValueType != REG_DWORD) ||
                (!snapshot.priorityValueExisted && (snapshot.priorityValueType != 0 ||
                                                     snapshot.originalPriorityValue != 0)) ||
                (!snapshot.executableKeyExisted && snapshot.perfKeyExisted))) return false;
        }
        return true;
    };

    if (bytes.size() == sizeof(State)) {
        State loaded{};
        std::memcpy(&loaded, bytes.data(), sizeof(loaded));
        if (loaded.magic != kStateMagic || loaded.version != kStateVersion ||
            loaded.bytes != sizeof(State) || !validateState(loaded)) return false;
        state_ = loaded;
        return true;
    }

    // Migração atómica V1 -> V2; preserva o watchdog e todos os snapshots antigos.
    if (bytes.size() == sizeof(LegacyStateV1)) {
        LegacyStateV1 legacy{};
        std::memcpy(&legacy, bytes.data(), sizeof(legacy));
        if (legacy.magic != kStateMagic || legacy.version != 1 ||
            legacy.bytes != sizeof(LegacyStateV1) || legacy.pendingBoot > 1 ||
            legacy.failedBoots > 2 || legacy.reserved != 0) return false;
        State migrated{};
        migrated.magic = kStateMagic;
        migrated.version = kStateVersion;
        migrated.bytes = sizeof(State);
        migrated.pendingBoot = legacy.pendingBoot;
        migrated.failedBoots = legacy.failedBoots;
        migrated.bootKey = legacy.bootKey;
        for (std::size_t i = 0; i < std::size(migrated.services); ++i) {
            const auto &old = legacy.services[i];
            if (old.valid > 1 || (old.valid && (old.id != i ||
                (old.startType != SERVICE_AUTO_START && old.startType != SERVICE_DEMAND_START &&
                 old.startType != SERVICE_DISABLED) || old.delayed > 1 ||
                (old.startType != SERVICE_AUTO_START && old.delayed != 0)))) return false;
            migrated.services[i] = {old.valid, old.id, old.startType, old.delayed};
        }
        for (std::size_t i = 0; i < std::size(migrated.tasks); ++i) {
            const auto &old = legacy.tasks[i];
            if (old.valid > 1 || (old.valid && (old.id != i || old.enabled > 1))) return false;
            migrated.tasks[i] = {old.valid, old.id, old.enabled};
        }
        state_ = migrated;
        return saveState();
    }
    return false;
}

bool ServiceEngine::saveState()
{
    const std::wstring path = statePath();
    if (path.empty()) return false;
    state_.magic = kStateMagic;
    state_.version = kStateVersion;
    state_.bytes = sizeof(State);
    return writeProtectedFile(path, &state_, sizeof(State));
}

bool ServiceEngine::beginBootCycle(bool &recoveryRequired)
{
    recoveryRequired = false;
    if (!stateReady_) return false;
    const std::uint64_t bootKey = currentBootKey();
    WatchdogState watchdog{state_.bootKey, state_.pendingBoot, state_.failedBoots};
    recoveryRequired = beginBoot(watchdog, bootKey);
    state_.bootKey = watchdog.bootKey;
    state_.pendingBoot = watchdog.pendingBoot;
    state_.failedBoots = watchdog.failedBoots;
    if (!saveState()) return false;
    return true;
}

bool ServiceEngine::markBootHealthy()
{
    if (!stateReady_) return false;
    WatchdogState watchdog{state_.bootKey, state_.pendingBoot, state_.failedBoots};
    markHealthy(watchdog);
    state_.pendingBoot = watchdog.pendingBoot;
    state_.failedBoots = watchdog.failedBoots;
    return saveState();
}

bool ServiceEngine::loadLedger()
{
    const std::wstring path = ledgerPath();
    if (path.empty()) return false;
    std::vector<std::uint8_t> bytes;
    const FileRead read = readSecureFile(path, kLedgerMaxBytes, bytes);
    if (read == FileRead::Missing) { ledger_ = ServiceLedger{}; return true; }
    if (read != FileRead::Ok) return false;
    ServiceLedger parsed;
    if (!ServiceLedger::parse(bytes.data(), bytes.size(), parsed)) return false; // nunca interpreta parcialmente
    ledger_ = std::move(parsed);
    return true;
}

bool ServiceEngine::saveLedger()
{
    const std::wstring path = ledgerPath();
    if (path.empty()) return false;
    const std::vector<std::uint8_t> bytes = ledger_.serialize();
    return writeProtectedFile(path, bytes.data(), static_cast<DWORD>(bytes.size()));
}

// Migração do ledger V2 (7 serviços fixos): copia primeiro, confirma, e só depois limpa a origem.
bool ServiceEngine::migrateLegacyServices()
{
    bool any = false;
    for (const auto &old : state_.services) any = any || old.valid;
    if (!any) return true;

    ServiceLedger next = ledger_;
    for (std::size_t i = 0; i < std::size(state_.services); ++i) {
        const auto &old = state_.services[i];
        if (!old.valid) continue;
        LedgerEntry entry;
        const std::string_view legacyName = kLegacyServiceNames[i];
        entry.name.assign(legacyName.begin(), legacyName.end());
        entry.startType = old.startType;
        entry.delayed = old.delayed;
        entry.wasRunning = 0;
        entry.appliedStartType = SERVICE_DISABLED;
        entry.mode = 0;
        entry.source = static_cast<std::uint32_t>(LedgerSource::MigratedFromV2);
        entry.verified = 1;
        entry.changedAt = 0;
        const auto result = next.record(entry);
        if (result != ServiceLedger::RecordResult::Added && result != ServiceLedger::RecordResult::AlreadyPresent)
            return false;
    }
    const ServiceLedger before = ledger_;
    ledger_ = next;
    if (!saveLedger()) { ledger_ = before; return false; }

    // Confirma no disco antes de apagar a origem.
    std::vector<std::uint8_t> bytes;
    ServiceLedger reloaded;
    if (readSecureFile(ledgerPath(), kLedgerMaxBytes, bytes) != FileRead::Ok ||
        !ServiceLedger::parse(bytes.data(), bytes.size(), reloaded)) { ledger_ = before; return false; }
    for (std::size_t i = 0; i < std::size(state_.services); ++i) {
        if (!state_.services[i].valid) continue;
        const std::string_view legacyName = kLegacyServiceNames[i];
        if (!reloaded.find(std::u16string(legacyName.begin(), legacyName.end()))) { ledger_ = before; return false; }
    }
    const State backup = state_;
    for (auto &old : state_.services) old = {};
    if (!saveState()) state_ = backup; // os dados antigos ficam; duplicados são inofensivos
    return true;
}

bool ServiceEngine::disableService(const std::u16string &requested, std::uint32_t modeValue,
                                   Response &response, DWORD &error)
{
    namespace scm = vytrix::service::scm;
    error = ERROR_SUCCESS;
    if (!ledgerReady_) {
        error = ERROR_INVALID_STATE;
        setMessage(response, "Ledger de servicos indisponivel; operacao bloqueada.");
        return false;
    }
    const auto mode = static_cast<DisableMode>(modeValue);

    // 1. O nome tem de existir como serviço Win32 real (resolve também maiúsculas/minúsculas).
    std::wstring canonical;
    error = scm::canonicalName(scm::widen(requested), canonical);
    if (error != ERROR_SUCCESS) {
        setMessage(response, "Servico inexistente.");
        response.failCount = 1;
        return false;
    }

    // 2. Factos atuais + contexto da máquina, lidos agora (não os da interface).
    ServiceFacts facts;
    error = scm::inspect(canonical, facts);
    if (error != ERROR_SUCCESS) {
        setMessage(response, "Nao foi possivel ler a configuracao do servico.");
        response.failCount = 1;
        return false;
    }
    if (facts.startType == SERVICE_DISABLED) {
        response.skipCount = 1;
        response.flags |= kFlagServiceSkipped;
        setMessage(response, "Ja estava desativado; nao foi alterado.");
        return true;
    }
    const MachineContext context = scm::collectContext();
    const Classification classification = classify(facts, context);
    if (!eligibleForMode(mode, classification)) {
        error = ERROR_ACCESS_DENIED;
        response.failCount = 1;
        setMessage(response, "Recusado: servico protegido ou nao elegivel neste modo.");
        return false;
    }

    // 3. Estado original guardado de forma persistente ANTES de qualquer alteração.
    LedgerEntry entry;
    entry.name = scm::narrow16(canonical);
    entry.startType = facts.startType;
    entry.delayed = facts.startType == SERVICE_AUTO_START ? facts.delayed : 0;
    entry.wasRunning = (facts.state == SERVICE_RUNNING || facts.state == SERVICE_START_PENDING) ? 1u : 0u;
    entry.appliedStartType = SERVICE_DISABLED;
    entry.mode = modeValue;
    entry.source = static_cast<std::uint32_t>(LedgerSource::Dynamic);
    entry.verified = 0;
    entry.changedAt = nowFileTime();
    entry.operationId = ++operationCounter_;

    const bool hadEntry = ledger_.find(entry.name) != nullptr;
    const ServiceLedger backup = ledger_;
    if (!hadEntry) {
        if (ledger_.record(entry) != ServiceLedger::RecordResult::Added || !saveLedger()) {
            ledger_ = backup;
            error = ERROR_WRITE_FAULT;
            response.failCount = 1;
            setMessage(response, "Nao foi possivel guardar o estado original; nada foi alterado.");
            return false;
        }
    }
    const LedgerEntry original = *ledger_.find(entry.name); // o que descreve o estado ANTERIOR ao VYTRIX

    // 4. Alteração do tipo de arranque + verificação.
    error = scm::writeStart(canonical, SERVICE_DISABLED, 0);
    DWORD verifiedType = 0, verifiedDelayed = 0, verifiedState = 0;
    if (error == ERROR_SUCCESS) {
        error = scm::queryStart(canonical, verifiedType, verifiedDelayed, verifiedState);
        if (error == ERROR_SUCCESS && verifiedType != SERVICE_DISABLED) error = ERROR_INVALID_STATE;
    }
    if (error != ERROR_SUCCESS) {
        const DWORD failure = error;
        const DWORD rollback = scm::writeStart(canonical, original.startType, original.delayed);
        DWORD t = 0, d = 0, st = 0;
        const bool rolledBack = rollback == ERROR_SUCCESS &&
            scm::queryStart(canonical, t, d, st) == ERROR_SUCCESS && t == original.startType &&
            (t != SERVICE_AUTO_START || d == original.delayed);
        if (rolledBack && !hadEntry) { ledger_.remove(entry.name); saveLedger(); }
        error = failure;
        response.failCount = 1;
        setMessage(response, rolledBack ? "Alteracao nao confirmada; estado anterior reposto."
                                        : "Alteracao nao confirmada; o estado original ficou guardado para reposicao.");
        return false;
    }
    if (LedgerEntry *stored = ledger_.findMutable(entry.name)) { stored->verified = 1; saveLedger(); }

    // 5. Paragem imediata: passo separado, só quando permitido e sem dependentes ativos.
    bool stoppedNow = false;
    const bool wasRunning = facts.state == SERVICE_RUNNING;
    if (classification.stopAllowed && wasRunning) {
        ServiceFacts again;
        bool dependentsInactive = scm::inspect(canonical, again) == ERROR_SUCCESS && again.dependentsKnown;
        if (dependentsInactive)
            for (const auto &dep : again.dependents)
                if (dep.startType != kScStartDisabled || dep.state != kScStateStopped) dependentsInactive = false;
        if (dependentsInactive) {
            LedgerEntry *stored = ledger_.findMutable(entry.name);
            const bool track = stored && stored->wasRunning == 1;
            if (track) { stored->stoppedByVytrix = 1; saveLedger(); }
            scm::stopService(canonical, 8000, stoppedNow);
            if (!stoppedNow && track) {
                if (LedgerEntry *s2 = ledger_.findMutable(entry.name)) { s2->stoppedByVytrix = 0; saveLedger(); }
            }
        }
    }
    response.okCount = 1;
    if (stoppedNow) response.flags |= kFlagServiceStoppedNow;
    setMessage(response, stoppedNow ? "Arranque desativado e servico parado agora."
        : wasRunning ? "Arranque desativado; o servico continua em execucao ate ao proximo arranque do servico."
                     : "Arranque desativado; o servico ja estava parado.");
    return true;
}

ServiceEngine::RestoreOutcome ServiceEngine::restoreLedgerService(const std::u16string &name, DWORD &error, bool &warning)
{
    namespace scm = vytrix::service::scm;
    error = ERROR_SUCCESS;
    warning = false;
    const LedgerEntry *found = ledger_.find(name);
    if (!found) return RestoreOutcome::NothingToDo;
    const LedgerEntry entry = *found; // cópia: a entrada só sai do ledger depois de verificada
    const std::wstring wideName = scm::widen(entry.name);

    DWORD currentType = 0, currentDelayed = 0, currentState = 0;
    error = scm::queryStart(wideName, currentType, currentDelayed, currentState);
    if (error == ERROR_SERVICE_DOES_NOT_EXIST) {
        // O serviço foi desinstalado: não há nada a repor. A entrada deixa de ter objeto.
        ledger_.remove(entry.name);
        if (!saveLedger()) { ledger_.record(entry); error = ERROR_WRITE_FAULT; return RestoreOutcome::Failed; }
        error = ERROR_SUCCESS;
        return RestoreOutcome::NothingToDo;
    }
    if (error != ERROR_SUCCESS) return RestoreOutcome::Failed;

    error = scm::writeStart(wideName, entry.startType, entry.delayed);
    if (error == ERROR_SUCCESS) {
        error = scm::queryStart(wideName, currentType, currentDelayed, currentState);
        if (error == ERROR_SUCCESS && (currentType != entry.startType ||
            (entry.startType == SERVICE_AUTO_START && currentDelayed != entry.delayed))) error = ERROR_INVALID_STATE;
    }
    if (error != ERROR_SUCCESS) return RestoreOutcome::Failed; // entrada preservada para nova tentativa

    // Estado de execução: só se foi o VYTRIX a parar o serviço, ele estava a correr e
    // o arranque original permite que corra. Nunca inicia serviços que estavam parados/Disabled.
    if (entry.stoppedByVytrix == 1 && entry.wasRunning == 1 && entry.startType != SERVICE_DISABLED &&
        currentState != SERVICE_RUNNING && currentState != SERVICE_START_PENDING) {
        if (scm::startService(wideName, 8000) != ERROR_SUCCESS) warning = true;
    }

    ledger_.remove(entry.name);
    if (!saveLedger()) {
        ledger_.record(entry);
        error = ERROR_WRITE_FAULT;
        return RestoreOutcome::Failed;
    }
    return RestoreOutcome::Restored;
}

bool ServiceEngine::restoreServiceByName(const std::u16string &name, Response &response, DWORD &error)
{
    if (!ledgerReady_) {
        error = ERROR_INVALID_STATE;
        setMessage(response, "Ledger de servicos indisponivel; operacao bloqueada.");
        return false;
    }
    bool warning = false;
    switch (restoreLedgerService(name, error, warning)) {
    case RestoreOutcome::Restored:
        response.okCount = 1;
        setMessage(response, warning ? "Arranque original reposto e verificado; nao foi possivel reiniciar o servico agora."
                                     : "Servico restaurado e verificado.");
        return true;
    case RestoreOutcome::NothingToDo:
        response.skipCount = 1;
        response.flags |= kFlagServiceSkipped;
        setMessage(response, "Sem alteracao do VYTRIX para repor neste servico.");
        return true;
    case RestoreOutcome::Failed:
        break;
    }
    response.failCount = 1;
    setMessage(response, "Nao foi possivel restaurar o servico; o registo foi preservado.");
    return false;
}

// Só serviços do ledger. Não toca em tarefas, PerfOptions nem energia.
bool ServiceEngine::restoreAllServicesInternal(Response *response, DWORD *errorCode)
{
    std::uint32_t ok = 0, failed = 0, skipped = 0;
    DWORD lastError = ERROR_SUCCESS;
    if (!ledgerReady_) {
        if (errorCode) *errorCode = ERROR_INVALID_STATE;
        if (response) { setMessage(*response, "Ledger de servicos indisponivel; nada foi restaurado."); response->failCount = 1; }
        return false;
    }
    std::vector<std::u16string> names;
    for (const LedgerEntry &entry : ledger_.entries()) names.push_back(entry.name);
    for (const std::u16string &name : names) {
        DWORD error = ERROR_SUCCESS;
        bool warning = false;
        switch (restoreLedgerService(name, error, warning)) {
        case RestoreOutcome::Restored: ++ok; break;
        case RestoreOutcome::NothingToDo: ++skipped; break;
        case RestoreOutcome::Failed: ++failed; lastError = error; break;
        }
    }
    if (errorCode) *errorCode = lastError;
    if (response) {
        response->okCount = ok;
        response->failCount = failed;
        response->skipCount = skipped;
        setMessage(*response, failed == 0 ? "Servicos restaurados e verificados."
                                          : "Alguns servicos nao puderam ser restaurados; os registos foram preservados.");
    }
    return failed == 0;
}

bool ServiceEngine::restoreService(std::uint32_t id, DWORD *errorCode)
{
    if (id >= std::size(state_.services)) { if (errorCode) *errorCode = ERROR_INVALID_PARAMETER; return false; }
    auto &snapshot = state_.services[id];
    if (!snapshot.valid) return true;
    if (snapshot.id != id ||
        (snapshot.startType != SERVICE_AUTO_START && snapshot.startType != SERVICE_DEMAND_START &&
         snapshot.startType != SERVICE_DISABLED) || snapshot.delayed > 1 ||
        (snapshot.startType != SERVICE_AUTO_START && snapshot.delayed != 0)) {
        if (errorCode) *errorCode = ERROR_INVALID_DATA;
        return false;
    }
    const std::wstring name(kLegacyServiceNames[id].begin(), kLegacyServiceNames[id].end());
    DWORD error = writeService(name.c_str(), snapshot.startType, snapshot.delayed);
    if (error == ERROR_SUCCESS) {
        DWORD actual = 0, delayed = 0;
        error = queryService(name.c_str(), actual, delayed);
        if (error == ERROR_SUCCESS && (actual != snapshot.startType ||
            (actual == SERVICE_AUTO_START && delayed != snapshot.delayed))) error = ERROR_INVALID_STATE;
    }
    if (error != ERROR_SUCCESS) { if (errorCode) *errorCode = error; return false; }
    const ServiceSnapshot saved = snapshot;
    snapshot = {};
    if (!saveState()) {
        snapshot = saved;
        if (errorCode) *errorCode = ERROR_WRITE_FAULT;
        return false;
    }
    return true;
}

bool ServiceEngine::setTaskEnabled(std::uint32_t id, bool enabled, DWORD *errorCode)
{
    if (id >= std::size(state_.tasks)) { if (errorCode) *errorCode = ERROR_INVALID_PARAMETER; return false; }
    bool original = false;
    DWORD error = queryTask(id, original);
    if (error != ERROR_SUCCESS) { if (errorCode) *errorCode = error; return false; }
    if (original == enabled) return true;
    auto &snapshot = state_.tasks[id];
    if (!snapshot.valid) {
        snapshot = {1u, id, original ? 1u : 0u};
        if (!saveState()) { snapshot = {}; if (errorCode) *errorCode = ERROR_WRITE_FAULT; return false; }
    }
    error = writeTask(id, enabled);
    if (error == ERROR_SUCCESS) return true;
    bool actual = false;
    const DWORD rollback = writeTask(id, snapshot.enabled != 0);
    const DWORD verifyError = queryTask(id, actual);
    if (rollback == ERROR_SUCCESS && verifyError == ERROR_SUCCESS && actual == (snapshot.enabled != 0)) {
        const TaskSnapshot saved = snapshot;
        snapshot = {};
        if (!saveState()) snapshot = saved;
    }
    if (errorCode) *errorCode = error;
    return false;
}

bool ServiceEngine::restoreTask(std::uint32_t id, DWORD *errorCode)
{
    if (id >= std::size(state_.tasks)) { if (errorCode) *errorCode = ERROR_INVALID_PARAMETER; return false; }
    auto &snapshot = state_.tasks[id];
    if (!snapshot.valid) return true;
    if (snapshot.id != id || snapshot.enabled > 1) { if (errorCode) *errorCode = ERROR_INVALID_DATA; return false; }
    const bool enabled = snapshot.enabled != 0;
    DWORD error = writeTask(id, enabled);
    if (error != ERROR_SUCCESS) { if (errorCode) *errorCode = error; return false; }
    const TaskSnapshot saved = snapshot;
    snapshot = {};
    if (!saveState()) {
        snapshot = saved;
        if (errorCode) *errorCode = ERROR_WRITE_FAULT;
        return false;
    }
    return true;
}

bool ServiceEngine::setGamePerfPriority(std::uint32_t id, DWORD priority, DWORD *errorCode)
{
    if (id >= kGamePerfTargets.size() || priority != kIfeoAboveNormalValue) {
        if (errorCode) *errorCode = ERROR_INVALID_PARAMETER;
        return false;
    }
    if (state_.expertRestorePointReady == 0) {
        if (errorCode) *errorCode = ERROR_INVALID_STATE;
        return false;
    }

    const std::wstring executable(kGamePerfTargets[id].executable.begin(), kGamePerfTargets[id].executable.end());
    const std::wstring executablePath = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Image File Execution Options\\" + executable;
    const std::wstring perfPath = executablePath + L"\\PerfOptions";
    HKEY executableKey = nullptr;
    HKEY perfKey = nullptr;
    DWORD originalPriority = 0;
    DWORD originalType = 0;
    DWORD originalBytes = sizeof(originalPriority);
    bool executableKeyExisted = false;
    bool perfKeyExisted = false;
    bool priorityValueExisted = false;

    LSTATUS status = RegOpenKeyExW(HKEY_LOCAL_MACHINE, executablePath.c_str(), 0,
                                   KEY_QUERY_VALUE | KEY_WOW64_64KEY, &executableKey);
    if (status == ERROR_SUCCESS) executableKeyExisted = true;
    else if (status != ERROR_FILE_NOT_FOUND && status != ERROR_PATH_NOT_FOUND) {
        if (errorCode) *errorCode = status;
        return false;
    }
    if (executableKey) RegCloseKey(executableKey);

    status = RegOpenKeyExW(HKEY_LOCAL_MACHINE, perfPath.c_str(), 0,
                           KEY_QUERY_VALUE | KEY_WOW64_64KEY, &perfKey);
    if (status == ERROR_SUCCESS) perfKeyExisted = true;
    else if (status != ERROR_FILE_NOT_FOUND && status != ERROR_PATH_NOT_FOUND) {
        if (errorCode) *errorCode = status;
        return false;
    }
    if (perfKey) {
        status = RegQueryValueExW(perfKey, L"CpuPriorityClass", nullptr, &originalType,
                                  reinterpret_cast<LPBYTE>(&originalPriority), &originalBytes);
        if (status == ERROR_SUCCESS) {
            if (originalType != REG_DWORD || originalBytes != sizeof(originalPriority)) {
                RegCloseKey(perfKey);
                if (errorCode) *errorCode = ERROR_DATATYPE_MISMATCH;
                return false;
            }
            priorityValueExisted = true;
        } else if (status != ERROR_FILE_NOT_FOUND) {
            RegCloseKey(perfKey);
            if (errorCode) *errorCode = status;
            return false;
        }
        RegCloseKey(perfKey);
    }

    auto &snapshot = state_.gamePerf[id];
    if (snapshot.valid && snapshot.id != id) {
        if (errorCode) *errorCode = ERROR_INVALID_DATA;
        return false;
    }
    if (!snapshot.valid) {
        // Não assumir propriedade de uma configuração idêntica que já existia.
        if (priorityValueExisted && originalPriority == priority) {
            if (errorCode) *errorCode = ERROR_SUCCESS;
            return true;
        }
        snapshot = {1u, id, executableKeyExisted ? 1u : 0u, perfKeyExisted ? 1u : 0u,
                    priorityValueExisted ? 1u : 0u, priorityValueExisted ? originalType : 0u,
                    priorityValueExisted ? originalPriority : 0u};
        if (!saveState()) {
            snapshot = {};
            if (errorCode) *errorCode = ERROR_WRITE_FAULT;
            return false;
        }
    }

    HKEY writablePerfKey = nullptr;
    DWORD disposition = 0;
    status = RegCreateKeyExW(HKEY_LOCAL_MACHINE, perfPath.c_str(), 0, nullptr, 0,
                             KEY_QUERY_VALUE | KEY_SET_VALUE | KEY_WOW64_64KEY,
                             nullptr, &writablePerfKey, &disposition);
    if (status == ERROR_SUCCESS) {
        status = RegSetValueExW(writablePerfKey, L"CpuPriorityClass", 0, REG_DWORD,
                                reinterpret_cast<const BYTE *>(&priority), sizeof(priority));
    }
    DWORD actual = 0, actualType = 0, actualBytes = sizeof(actual);
    if (status == ERROR_SUCCESS) {
        status = RegQueryValueExW(writablePerfKey, L"CpuPriorityClass", nullptr, &actualType,
                                  reinterpret_cast<LPBYTE>(&actual), &actualBytes);
        if (status == ERROR_SUCCESS && (actualType != REG_DWORD || actualBytes != sizeof(actual) || actual != priority))
            status = ERROR_INVALID_STATE;
    }
    if (writablePerfKey) RegCloseKey(writablePerfKey);

    if (status != ERROR_SUCCESS) {
        DWORD rollbackError = ERROR_SUCCESS;
        restoreGamePerfPriority(id, &rollbackError);
        if (errorCode) *errorCode = status;
        return false;
    }
    if (errorCode) *errorCode = ERROR_SUCCESS;
    return true;
}

bool ServiceEngine::restoreGamePerfPriority(std::uint32_t id, DWORD *errorCode)
{
    if (id >= std::size(state_.gamePerf)) {
        if (errorCode) *errorCode = ERROR_INVALID_PARAMETER;
        return false;
    }
    auto &snapshot = state_.gamePerf[id];
    if (!snapshot.valid) {
        if (errorCode) *errorCode = ERROR_SUCCESS;
        return true;
    }
    if (snapshot.id != id || snapshot.executableKeyExisted > 1 || snapshot.perfKeyExisted > 1 ||
        snapshot.priorityValueExisted > 1 ||
        (snapshot.priorityValueExisted && snapshot.priorityValueType != REG_DWORD) ||
        (!snapshot.priorityValueExisted && (snapshot.priorityValueType != 0 || snapshot.originalPriorityValue != 0)) ||
        (!snapshot.executableKeyExisted && snapshot.perfKeyExisted)) {
        if (errorCode) *errorCode = ERROR_INVALID_DATA;
        return false;
    }

    const std::wstring executable(kGamePerfTargets[id].executable.begin(), kGamePerfTargets[id].executable.end());
    const std::wstring executablePath = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Image File Execution Options\\" + executable;
    const std::wstring perfPath = executablePath + L"\\PerfOptions";
    HKEY perfKey = nullptr;
    LSTATUS status = RegCreateKeyExW(HKEY_LOCAL_MACHINE, perfPath.c_str(), 0, nullptr, 0,
                                     KEY_QUERY_VALUE | KEY_SET_VALUE | KEY_WOW64_64KEY,
                                     nullptr, &perfKey, nullptr);
    if (status != ERROR_SUCCESS) {
        if (errorCode) *errorCode = status;
        return false;
    }

    if (snapshot.priorityValueExisted) {
        status = RegSetValueExW(perfKey, L"CpuPriorityClass", 0, REG_DWORD,
                                reinterpret_cast<const BYTE *>(&snapshot.originalPriorityValue),
                                sizeof(snapshot.originalPriorityValue));
    } else {
        status = RegDeleteValueW(perfKey, L"CpuPriorityClass");
        if (status == ERROR_FILE_NOT_FOUND) status = ERROR_SUCCESS;
    }

    DWORD actual = 0, actualType = 0, actualBytes = sizeof(actual);
    if (status == ERROR_SUCCESS && snapshot.priorityValueExisted) {
        status = RegQueryValueExW(perfKey, L"CpuPriorityClass", nullptr, &actualType,
                                  reinterpret_cast<LPBYTE>(&actual), &actualBytes);
        if (status == ERROR_SUCCESS && (actualType != REG_DWORD || actualBytes != sizeof(actual) ||
                                        actual != snapshot.originalPriorityValue)) status = ERROR_INVALID_STATE;
    } else if (status == ERROR_SUCCESS) {
        status = RegQueryValueExW(perfKey, L"CpuPriorityClass", nullptr, nullptr, nullptr, nullptr);
        if (status == ERROR_SUCCESS) status = ERROR_INVALID_STATE;
        else if (status == ERROR_FILE_NOT_FOUND) status = ERROR_SUCCESS;
    }
    RegCloseKey(perfKey);
    if (status != ERROR_SUCCESS) {
        if (errorCode) *errorCode = status;
        return false;
    }

    // Remover apenas as chaves vazias criadas por esta operação; nunca apagar valores alheios.
    if (!snapshot.perfKeyExisted) {
        const LSTATUS removePerf = RegDeleteKeyExW(HKEY_LOCAL_MACHINE, perfPath.c_str(), KEY_WOW64_64KEY, 0);
        (void)removePerf; // ERROR_KEY_HAS_CHILDREN/ACCESS_DENIED significa que há dados de terceiros; preservar.
    }
    if (!snapshot.executableKeyExisted) {
        const LSTATUS removeExecutable = RegDeleteKeyExW(HKEY_LOCAL_MACHINE, executablePath.c_str(), KEY_WOW64_64KEY, 0);
        (void)removeExecutable;
    }

    const GamePerfSnapshot saved = snapshot;
    snapshot = {};
    if (!saveState()) {
        snapshot = saved;
        if (errorCode) *errorCode = ERROR_WRITE_FAULT;
        return false;
    }
    if (errorCode) *errorCode = ERROR_SUCCESS;
    return true;
}

bool ServiceEngine::createRestorePoint(DWORD *errorCode)
{
    RESTOREPOINTINFOW info{};
    info.dwEventType = BEGIN_SYSTEM_CHANGE;
    info.dwRestorePtType = MODIFY_SETTINGS;
    info.llSequenceNumber = 0;
    info.szDescription[0] = L'\0';
    wcscpy_s(info.szDescription, _countof(info.szDescription), L"VYTRIX - antes de optimizações Expert");
    STATEMGRSTATUS status{};
    if (!SRSetRestorePointW(&info, &status) || status.nStatus != ERROR_SUCCESS) {
        if (errorCode) *errorCode = status.nStatus == ERROR_SUCCESS ? GetLastError() : status.nStatus;
        return false;
    }
    info.dwEventType = END_SYSTEM_CHANGE;
    info.llSequenceNumber = status.llSequenceNumber;
    STATEMGRSTATUS endStatus{};
    if (!SRSetRestorePointW(&info, &endStatus) || endStatus.nStatus != ERROR_SUCCESS) {
        if (errorCode) *errorCode = endStatus.nStatus == ERROR_SUCCESS ? GetLastError() : endStatus.nStatus;
        return false;
    }
    state_.expertRestorePointReady = 1;
    if (!saveState()) {
        state_.expertRestorePointReady = 0;
        if (errorCode) *errorCode = ERROR_WRITE_FAULT;
        return false;
    }
    if (errorCode) *errorCode = ERROR_SUCCESS;
    return true;
}

bool ServiceEngine::restoreAllInternal(DWORD *errorCode)
{
    DWORD lastError = ERROR_SUCCESS;
    bool success = true;
    if (!restoreAllServicesInternal(nullptr, &lastError)) success = false;
    // Restos do formato V2 que a migração não conseguiu mover (preservados, nunca apagados às cegas).
    for (std::uint32_t i = 0; i < std::size(state_.services); ++i) {
        if (state_.services[i].valid && !restoreService(i, &lastError)) success = false;
    }
    for (std::uint32_t i = 0; i < std::size(state_.tasks); ++i) {
        if (state_.tasks[i].valid && !restoreTask(i, &lastError)) success = false;
    }
    for (std::uint32_t i = 0; i < std::size(state_.gamePerf); ++i) {
        if (state_.gamePerf[i].valid && !restoreGamePerfPriority(i, &lastError)) success = false;
    }
    if (errorCode) *errorCode = lastError;
    return success;
}

bool ServiceEngine::restoreAll(Response *response)
{
    DWORD error = ERROR_SUCCESS;
    const bool success = restoreAllInternal(&error);
    if (response) {
        response->status = success ? 0u : 1u;
        response->win32Error = error;
        setMessage(*response, success ? "Restauro concluido e verificado." : "Algumas alteracoes nao puderam ser restauradas; os respetivos snapshots foram mantidos.");
    }
    return success;
}

void ServiceEngine::setMessage(Response &response, const char *message)
{
    std::size_t index = 0;
    for (; message[index] != '\0' && index + 1 < sizeof(response.message); ++index)
        response.message[index] = message[index];
    response.message[index] = '\0';
}

bool ServiceEngine::execute(const Request &request, Response &response)
{
    response = {};
    if (!stateReady_ || !validate(request)) {
        response.status = 1;
        response.win32Error = ERROR_INVALID_PARAMETER;
        setMessage(response, "Pedido invalido ou estado protegido indisponivel.");
        return false;
    }
    DWORD error = ERROR_SUCCESS;
    bool success = false;
    switch (static_cast<Action>(request.action)) {
    case Action::Ping:
        success = true;
        setMessage(response, "Servico VYTRIX disponivel.");
        break;
    case Action::GetStatus:
        success = true;
        response.failedBoots = state_.failedBoots;
        for (const auto &item : state_.services) response.snapshotCount += item.valid ? 1u : 0u;
        response.snapshotCount += static_cast<std::uint32_t>(ledger_.size());
        response.okCount = static_cast<std::uint32_t>(ledger_.size());
        for (const auto &item : state_.services) response.okCount += item.valid ? 1u : 0u;
        for (const auto &item : state_.tasks) response.snapshotCount += item.valid ? 1u : 0u;
        response.flags = state_.pendingBoot ? 1u : 0u;
        if (state_.expertRestorePointReady) response.flags |= 1u << 1;
        for (std::size_t i = 0; i < std::size(state_.gamePerf); ++i) {
            if (state_.gamePerf[i].valid) {
                ++response.snapshotCount;
                response.flags |= (1u << (i + 2));
            }
        }
        setMessage(response, state_.pendingBoot ? "Arranque pendente de validacao." : "Ultimo arranque validado.");
        break;
    case Action::MarkBootHealthy:
        success = markBootHealthy();
        setMessage(response, success ? "Arranque marcado como saudavel." : "Nao foi possivel guardar o estado do watchdog.");
        break;
    case Action::DisableService: {
        const std::u16string name(request.serviceName);
        success = disableService(name, request.value, response, error);
        response.status = success ? 0u : 1u;
        response.win32Error = error;
        return success;
    }
    case Action::RestoreServiceByName: {
        const std::u16string name(request.serviceName);
        success = restoreServiceByName(name, response, error);
        response.status = success ? 0u : 1u;
        response.win32Error = error;
        return success;
    }
    case Action::ListLedgerEntry: {
        success = true;
        const auto &entries = ledger_.entries();
        if (!ledgerReady_ || request.resourceId >= entries.size()) {
            response.flags |= kFlagServiceSkipped; // marcador de fim da lista
            setMessage(response, "Fim da lista.");
        } else {
            const std::string name = vytrix::service::scm::utf8(vytrix::service::scm::widen(entries[request.resourceId].name));
            if (name.empty() || name.size() >= sizeof(response.message)) {
                response.flags |= kFlagServiceSkipped;
                setMessage(response, "");
            } else {
                setMessage(response, name.c_str());
            }
        }
        break;
    }
    case Action::RestoreAllServices:
        success = restoreAllServicesInternal(&response, &error);
        response.status = success ? 0u : 1u;
        response.win32Error = error;
        return success;
    case Action::SetTaskEnabled:
        success = setTaskEnabled(request.resourceId, request.value != 0, &error);
        setMessage(response, success ? "Tarefa atualizada e verificada." : "Nao foi possivel alterar a tarefa.");
        break;
    case Action::RestoreTask:
        success = restoreTask(request.resourceId, &error);
        setMessage(response, success ? "Tarefa restaurada e verificada." : "Nao foi possivel restaurar a tarefa.");
        break;
    case Action::SetGamePerfPriority:
        success = setGamePerfPriority(request.resourceId, request.value, &error);
        setMessage(response, success ? "PerfOptions de jogo aplicado e verificado; o valor e experimental." :
                   (error == ERROR_INVALID_STATE ? "Cria primeiro um ponto de restauro do Windows." :
                    "Nao foi possivel aplicar a prioridade persistente do jogo."));
        break;
    case Action::RestoreGamePerfPriority:
        success = restoreGamePerfPriority(request.resourceId, &error);
        setMessage(response, success ? "PerfOptions original restaurado e verificado." :
                   "Nao foi possivel restaurar PerfOptions; o snapshot foi preservado.");
        break;
    case Action::CreateRestorePoint:
        success = createRestorePoint(&error);
        setMessage(response, success ? "Ponto de restauro do Windows criado." : "Nao foi possivel criar o ponto de restauro.");
        break;
    case Action::RestoreAll:
        return restoreAll(&response);
    default:
        error = ERROR_INVALID_FUNCTION;
        success = false;
        setMessage(response, "Acao desconhecida.");
        break;
    }
    response.status = success ? 0u : 1u;
    response.win32Error = error;
    return success;
}

#else

bool ServiceEngine::initialize() { stateReady_ = false; return false; }
bool ServiceEngine::beginBootCycle(bool &recoveryRequired) { recoveryRequired = false; return false; }
bool ServiceEngine::markBootHealthy() { return false; }
bool ServiceEngine::execute(const Request &, Response &) { return false; }
bool ServiceEngine::restoreAll(Response *) { return false; }

#endif

} // namespace vytrix::service
