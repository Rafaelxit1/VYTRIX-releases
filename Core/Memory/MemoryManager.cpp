#include "MemoryManager.h"

#include "Memory/MemoryCleanPolicy.h"
#include "Net/NetStats.h"
#include "System/Elevation.h"

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QSet>
#include <QStandardPaths>
#include <QtConcurrent>

#include <algorithm>
#include <map>
#include <mutex>
#include <set>
#include <vector>

#ifdef _WIN32
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#  include <psapi.h>
#  include <tlhelp32.h>
#  include <winsvc.h>
#  include <softpub.h>
#  include <wintrust.h>
#  include <wincrypt.h>
#endif

namespace {

constexpr double kGb = 1024.0 * 1024.0 * 1024.0;
constexpr double kMb = 1024.0 * 1024.0;
constexpr int kHistoryMax = 120;

#ifdef _WIN32

struct WindowScan {
    std::set<DWORD> pids;
    std::map<DWORD, std::vector<HWND>> windows;
};

BOOL CALLBACK enumWindowsProc(HWND hwnd, LPARAM lp)
{
    auto *scan = reinterpret_cast<WindowScan *>(lp);
    if (!IsWindowVisible(hwnd) || GetWindow(hwnd, GW_OWNER) != nullptr) return TRUE;
    if (GetWindowTextLengthW(hwnd) <= 0) return TRUE;
    if (GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) return TRUE;
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (!pid) return TRUE;
    scan->pids.insert(pid);
    scan->windows[pid].push_back(hwnd);
    return TRUE;
}

QString exePath(HANDLE h)
{
    wchar_t buf[MAX_PATH * 2];
    DWORD len = static_cast<DWORD>(std::size(buf));
    if (QueryFullProcessImageNameW(h, 0, buf, &len)) return QString::fromWCharArray(buf, static_cast<int>(len));
    return {};
}

ULONGLONG toU64(const FILETIME &ft)
{
    return (static_cast<ULONGLONG>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
}

// Identidade temporal de um PID: criação + tempo de CPU. A criação distingue um PID reutilizado.
bool processTimes(HANDLE h, ULONGLONG &created, ULONGLONG &cpu)
{
    FILETIME c{}, e{}, k{}, u{};
    if (!GetProcessTimes(h, &c, &e, &k, &u)) return false;
    created = toU64(c);
    cpu = toU64(k) + toU64(u);
    return true;
}

QString windowsDirectory()
{
    static const QString dir = [] {
        wchar_t buf[MAX_PATH]{};
        const UINT n = GetSystemWindowsDirectoryW(buf, MAX_PATH);
        return n > 0 && n < MAX_PATH ? QString::fromWCharArray(buf, static_cast<int>(n)).toLower() + QLatin1Char('\\') : QString();
    }();
    return dir;
}

bool underWindows(const QString &path)
{
    const QString lower = path.toLower();
    return !windowsDirectory().isEmpty() && lower.startsWith(windowsDirectory()) && !lower.contains(QStringLiteral(".."));
}

// PID → serviços hospedados (SCM). Processo associado a serviço nunca é fechado por esta página.
std::map<DWORD, QStringList> serviceHosts()
{
    std::map<DWORD, QStringList> out;
    SC_HANDLE manager = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT | SC_MANAGER_ENUMERATE_SERVICE);
    if (!manager) return out;
    DWORD resume = 0;
    std::vector<BYTE> buffer(64 * 1024);
    for (;;) {
        DWORD needed = 0, returned = 0;
        const BOOL ok = EnumServicesStatusExW(manager, SC_ENUM_PROCESS_INFO, SERVICE_WIN32, SERVICE_ACTIVE,
            buffer.data(), static_cast<DWORD>(buffer.size()), &needed, &returned, &resume, nullptr);
        if (!ok && GetLastError() != ERROR_MORE_DATA) break;
        const auto *items = reinterpret_cast<const ENUM_SERVICE_STATUS_PROCESSW *>(buffer.data());
        for (DWORD i = 0; i < returned; ++i)
            if (items[i].ServiceStatusProcess.dwProcessId != 0)
                out[items[i].ServiceStatusProcess.dwProcessId] << QString::fromWCharArray(items[i].lpServiceName);
        if (ok) break;
        if (needed > buffer.size()) buffer.resize(needed);
    }
    CloseServiceHandle(manager);
    return out;
}

QString exeOfCommand(const QString &command)
{
    QString text = command.trimmed();
    QString exe;
    if (text.startsWith(QLatin1Char('"'))) {
        const int end = text.indexOf(QLatin1Char('"'), 1);
        exe = end < 0 ? text.mid(1) : text.mid(1, end - 1);
    } else {
        const int dot = text.toLower().indexOf(QStringLiteral(".exe"));
        exe = dot >= 0 ? text.left(dot + 4) : text.section(QLatin1Char(' '), 0, 0);
    }
    wchar_t expanded[MAX_PATH * 2]{};
    const DWORD n = ExpandEnvironmentStringsW(reinterpret_cast<LPCWSTR>(exe.utf16()), expanded, static_cast<DWORD>(std::size(expanded)));
    return n > 0 && n <= std::size(expanded) ? QString::fromWCharArray(expanded) : exe;
}

// Executáveis configurados para arrancar com o Windows (chaves Run); só leitura.
QSet<QString> autostartExecutables()
{
    QSet<QString> out;
    struct Source { HKEY root; const wchar_t *path; REGSAM view; };
    const Source sources[] = {
        {HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0},
        {HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", KEY_WOW64_64KEY},
        {HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", KEY_WOW64_32KEY}
    };
    for (const Source &src : sources) {
        HKEY key = nullptr;
        if (RegOpenKeyExW(src.root, src.path, 0, KEY_READ | src.view, &key) != ERROR_SUCCESS) continue;
        for (DWORD i = 0;; ++i) {
            wchar_t name[256]{};
            DWORD nameLen = static_cast<DWORD>(std::size(name));
            wchar_t data[2048]{};
            DWORD dataBytes = sizeof(data) - sizeof(wchar_t), type = 0;
            const LONG r = RegEnumValueW(key, i, name, &nameLen, nullptr, &type, reinterpret_cast<LPBYTE>(data), &dataBytes);
            if (r == ERROR_NO_MORE_ITEMS) break;
            if (r != ERROR_SUCCESS || (type != REG_SZ && type != REG_EXPAND_SZ)) continue;
            out.insert(exeOfCommand(QString::fromWCharArray(data)).toLower());
        }
        RegCloseKey(key);
    }
    return out;
}

struct Signature { QString publisher; bool trusted = false; };

// Assinatura embebida do ficheiro (cache em memória; só consulta a cache de revogação local).
Signature signatureOf(const QString &path)
{
    static std::mutex mutex;
    static QHash<QString, Signature> cache;
    const QString key = path.toLower();
    {
        std::lock_guard<std::mutex> lock(mutex);
        const auto it = cache.constFind(key);
        if (it != cache.constEnd()) return *it;
    }
    Signature result;
    WINTRUST_FILE_INFO file{};
    file.cbStruct = sizeof(file);
    const std::wstring wide = path.toStdWString();
    file.pcwszFilePath = wide.c_str();
    WINTRUST_DATA data{};
    data.cbStruct = sizeof(data);
    data.dwUIChoice = WTD_UI_NONE;
    data.fdwRevocationChecks = WTD_REVOKE_NONE;
    data.dwUnionChoice = WTD_CHOICE_FILE;
    data.pFile = &file;
    data.dwStateAction = WTD_STATEACTION_VERIFY;
    data.dwProvFlags = WTD_CACHE_ONLY_URL_RETRIEVAL;
    GUID action = WINTRUST_ACTION_GENERIC_VERIFY_V2;
    const LONG status = WinVerifyTrust(nullptr, &action, &data);
    if (status == ERROR_SUCCESS) {
        result.trusted = true;
        if (CRYPT_PROVIDER_DATA *provider = WTHelperProvDataFromStateData(data.hWVTStateData)) {
            if (CRYPT_PROVIDER_SGNR *signer = WTHelperGetProvSignerFromChain(provider, 0, FALSE, 0)) {
                if (CRYPT_PROVIDER_CERT *cert = WTHelperGetProvCertFromChain(signer, 0)) {
                    wchar_t name[256]{};
                    if (CertGetNameStringW(cert->pCert, CERT_NAME_SIMPLE_DISPLAY_TYPE, 0, nullptr, name, static_cast<DWORD>(std::size(name))))
                        result.publisher = QString::fromWCharArray(name);
                }
            }
        }
    }
    data.dwStateAction = WTD_STATEACTION_CLOSE;
    WinVerifyTrust(nullptr, &action, &data);
    std::lock_guard<std::mutex> lock(mutex);
    cache.insert(key, result);
    return result;
}

QVariantMap collectSnapshot()
{
    QVariantMap out;
    MEMORYSTATUSEX ms{};
    ms.dwLength = sizeof ms;
    PERFORMANCE_INFORMATION pi{};
    pi.cb = sizeof pi;
    if (!GlobalMemoryStatusEx(&ms) || !GetPerformanceInfo(&pi, sizeof pi)) {
        out.insert(QStringLiteral("ok"), false);
        out.insert(QStringLiteral("error"), QStringLiteral("O Windows não devolveu as métricas de memória (erro %1).").arg(GetLastError()));
        return out;
    }
    out.insert(QStringLiteral("ok"), true);
    out.insert(QStringLiteral("totalGb"), static_cast<double>(ms.ullTotalPhys) / kGb);
    out.insert(QStringLiteral("availGb"), static_cast<double>(ms.ullAvailPhys) / kGb);
    out.insert(QStringLiteral("commitUsedGb"), static_cast<double>(pi.CommitTotal) * static_cast<double>(pi.PageSize) / kGb);
    out.insert(QStringLiteral("commitLimitGb"), static_cast<double>(pi.CommitLimit) * static_cast<double>(pi.PageSize) / kGb);

    WindowScan windows;
    EnumWindows(enumWindowsProc, reinterpret_cast<LPARAM>(&windows));
    DWORD foregroundPid = 0;
    if (HWND fg = GetForegroundWindow()) GetWindowThreadProcessId(fg, &foregroundPid);
    const std::map<DWORD, QStringList> hosts = serviceHosts();
    const QSet<QString> autostart = autostartExecutables();

    // CPU: variação do tempo de CPU entre duas análises consecutivas (a primeira devolve 0).
    static std::mutex cpuMutex;
    static std::map<std::pair<DWORD, ULONGLONG>, ULONGLONG> previousCpu;
    static ULONGLONG previousWall = 0;
    FILETIME nowFt{};
    GetSystemTimeAsFileTime(&nowFt);
    const ULONGLONG wall = toU64(nowFt);
    SYSTEM_INFO si{};
    GetSystemInfo(&si);
    const double cpus = std::max<DWORD>(1, si.dwNumberOfProcessors);
    std::lock_guard<std::mutex> cpuLock(cpuMutex);
    const ULONGLONG wallDelta = previousWall ? wall - previousWall : 0;
    std::map<std::pair<DWORD, ULONGLONG>, ULONGLONG> currentCpu;

    struct Group {
        QString name, path; int count = 0, accessible = 0; double ws = 0, priv = 0, cpu = 0;
        QVariantList pids, instances; QStringList services; bool window = false, foreground = false, serviceHost = false,
            suspicious = false; QString note;
    };
    struct Proc { DWORD ppid; QString name; };
    std::map<DWORD, Proc> table;
    std::vector<PROCESSENTRY32W> entries;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap != INVALID_HANDLE_VALUE) {
        PROCESSENTRY32W pe{};
        pe.dwSize = sizeof pe;
        for (BOOL ok = Process32FirstW(snap, &pe); ok; ok = Process32NextW(snap, &pe)) {
            if (pe.th32ProcessID == 0) continue;
            entries.push_back(pe);
            table[pe.th32ProcessID] = {pe.th32ParentProcessID, QString::fromWCharArray(pe.szExeFile).toLower()};
        }
        CloseHandle(snap);
    }

    std::map<QString, Group> groups;
    for (const PROCESSENTRY32W &pe : entries) {
        const QString name = QString::fromWCharArray(pe.szExeFile);
        QString path;
        double ws = 0, priv = 0, cpu = 0;
        bool accessible = false;
        ULONGLONG created = 0, cpuTime = 0;
        HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pe.th32ProcessID);
        if (h) {     // "Acesso não permitido": não interrompe a análise
            PROCESS_MEMORY_COUNTERS_EX pmc{};
            pmc.cb = sizeof pmc;
            if (GetProcessMemoryInfo(h, reinterpret_cast<PROCESS_MEMORY_COUNTERS *>(&pmc), sizeof pmc)) {
                accessible = true;
                ws = static_cast<double>(pmc.WorkingSetSize) / kMb;
                priv = static_cast<double>(pmc.PrivateUsage) / kMb;
            }
            path = exePath(h);
            if (processTimes(h, created, cpuTime)) {
                const auto key = std::make_pair(pe.th32ProcessID, created);
                currentCpu[key] = cpuTime;
                const auto prev = previousCpu.find(key);
                if (prev != previousCpu.end() && wallDelta > 0 && cpuTime >= prev->second)
                    cpu = 100.0 * static_cast<double>(cpuTime - prev->second) / (static_cast<double>(wallDelta) * cpus);
            }
            CloseHandle(h);
        }
        // Identidade do grupo = nome + caminho completo (nunca só o nome).
        Group &g = groups[name.toLower() + QLatin1Char('|') + path.toLower()];
        if (g.name.isEmpty()) { g.name = name; g.path = path; }
        ++g.count;
        if (accessible) ++g.accessible;
        g.ws += ws; g.priv += priv; g.cpu += cpu;
        g.pids.push_back(static_cast<uint>(pe.th32ProcessID));
        QVariantMap inst;
        inst.insert(QStringLiteral("pid"), static_cast<uint>(pe.th32ProcessID));
        inst.insert(QStringLiteral("created"), QString::number(created));
        g.instances.push_back(inst);
        if (windows.pids.count(pe.th32ProcessID)) g.window = true;
        if (pe.th32ProcessID == foregroundPid) g.foreground = true;
        const auto host = hosts.find(pe.th32ProcessID);
        if (host != hosts.end()) { g.serviceHost = true; g.services << host->second; }

        // svchost legítimo: caminho em System32 e pai services.exe. Fora disto é sinalizado.
        if (name.compare(QStringLiteral("svchost.exe"), Qt::CaseInsensitive) == 0) {
            const QString expected = windowsDirectory() + QStringLiteral("system32\\svchost.exe");
            const auto parent = table.find(pe.th32ParentProcessID);
            const bool parentOk = parent != table.end() && parent->second.name == QLatin1String("services.exe");
            if (!path.isEmpty() && (path.toLower() != expected || !parentOk)) {
                g.suspicious = true;
                g.note = QStringLiteral("svchost.exe fora do local esperado ou sem o processo pai services.exe: não é um worker legítimo do Windows.");
            }
        }
    }
    previousCpu = std::move(currentCpu);
    previousWall = wall;

    std::vector<Group> sorted;
    for (auto &kv : groups) sorted.push_back(kv.second);
    std::sort(sorted.begin(), sorted.end(), [](const Group &a, const Group &b) { return a.ws > b.ws; });
    QVariantList list;
    for (const Group &g : sorted) {
        if (list.size() >= 60) break;
        const bool prot = vx::net::isProtectedProcess(g.name.toStdString());
        const bool windowsComponent = !g.path.isEmpty() && underWindows(g.path);
        Signature sig;
        if (!g.path.isEmpty() && !windowsComponent) sig = signatureOf(g.path);
        const bool autoStart = !g.path.isEmpty() && autostart.contains(g.path.toLower());
        const QString role = (prot || (windowsComponent && !g.window)) ? QStringLiteral("system")
                            : g.serviceHost ? QStringLiteral("service")
                            : g.window ? QStringLiteral("app") : QStringLiteral("background");
        // Indicação contextual: NÃO depende do consumo (um processo pesado não é por isso dispensável).
        const bool dispensableHint = !prot && !g.serviceHost && !windowsComponent && !g.foreground && !g.suspicious && !g.path.isEmpty();
        QString reason;
        if (prot) reason = QStringLiteral("Processo do Windows ou de segurança: protegido");
        else if (g.serviceHost) reason = QStringLiteral("Associado a serviço do Windows: gere-o em Sistema › Serviços");
        else if (g.path.isEmpty()) reason = QStringLiteral("Caminho do executável inacessível: não é possível confirmar a identidade");
        else if (!g.window) reason = QStringLiteral("Sem janela (processo em segundo plano)");

        QStringList services = g.services;
        services.removeDuplicates();
        QVariantMap m;
        m.insert(QStringLiteral("id"), g.name.toLower() + QLatin1Char('|') + g.path.toLower());
        m.insert(QStringLiteral("name"), g.name);
        m.insert(QStringLiteral("count"), g.count);
        m.insert(QStringLiteral("workingMb"), g.ws);
        m.insert(QStringLiteral("privateMb"), g.priv);
        m.insert(QStringLiteral("cpuPct"), g.cpu);
        m.insert(QStringLiteral("path"), g.path);
        m.insert(QStringLiteral("pids"), g.pids);
        m.insert(QStringLiteral("instances"), g.instances);
        m.insert(QStringLiteral("hasWindow"), g.window);
        m.insert(QStringLiteral("foreground"), g.foreground);
        m.insert(QStringLiteral("isProtected"), prot);
        m.insert(QStringLiteral("accessDenied"), g.accessible == 0);
        m.insert(QStringLiteral("role"), role);
        m.insert(QStringLiteral("serviceHost"), g.serviceHost);
        m.insert(QStringLiteral("services"), services.mid(0, 6).join(QStringLiteral(", ")) + (services.size() > 6 ? QStringLiteral("…") : QString()));
        m.insert(QStringLiteral("publisher"), sig.publisher);
        m.insert(QStringLiteral("signed"), sig.trusted);
        m.insert(QStringLiteral("windowsComponent"), windowsComponent);
        m.insert(QStringLiteral("autostart"), autoStart);
        m.insert(QStringLiteral("suspicious"), g.suspicious);
        m.insert(QStringLiteral("identityNote"), g.note);
        m.insert(QStringLiteral("dispensableHint"), dispensableHint);
        m.insert(QStringLiteral("canClose"), g.window && !prot && !g.serviceHost && !g.path.isEmpty());
        m.insert(QStringLiteral("reason"), reason);
        list.push_back(m);
    }
    out.insert(QStringLiteral("processes"), list);
    return out;
}

// Pede o fecho normal (WM_CLOSE) às instâncias que o utilizador viu. Cada instância é
// revalidada AGORA por PID + hora de criação + caminho completo. Nunca usa o nome como identidade
// e nunca força o fecho (sem TerminateProcess, nem como recurso).
QVariantMap closeInstances(const QString &name, const QString &path, const QVariantList &instances)
{
    QVariantMap out;
    out.insert(QStringLiteral("name"), name);
    if (name.isEmpty() || path.isEmpty() || instances.isEmpty()) {
        out.insert(QStringLiteral("result"), QStringLiteral("invalid"));
        return out;
    }
    if (vx::net::isProtectedProcess(name.toStdString())) {
        out.insert(QStringLiteral("result"), QStringLiteral("protected"));
        return out;
    }
    const std::map<DWORD, QStringList> hosts = serviceHosts();

    struct Verified { DWORD pid; HANDLE handle; };
    std::vector<Verified> verified;
    int changed = 0, gone = 0, service = 0;
    for (const QVariant &v : instances) {
        const QVariantMap inst = v.toMap();
        const DWORD pid = inst.value(QStringLiteral("pid")).toUInt();
        const ULONGLONG created = inst.value(QStringLiteral("created")).toString().toULongLong();
        if (pid == 0 || pid == GetCurrentProcessId()) { ++changed; continue; }
        HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, pid);
        if (!h) { ++gone; continue; }
        ULONGLONG nowCreated = 0, cpu = 0;
        const bool timesOk = processTimes(h, nowCreated, cpu);
        const QString nowPath = exePath(h);
        if (!timesOk || nowCreated != created || nowPath.compare(path, Qt::CaseInsensitive) != 0) {
            ++changed;          // PID reutilizado ou binário diferente: nunca é tocado
            CloseHandle(h);
            continue;
        }
        if (hosts.count(pid)) { ++service; CloseHandle(h); continue; }
        verified.push_back({pid, h});
    }
    auto closeAll = [&] { for (const Verified &v : verified) CloseHandle(v.handle); };
    out.insert(QStringLiteral("skipped"), changed + service);
    if (verified.empty()) {
        out.insert(QStringLiteral("result"), service > 0 ? QStringLiteral("protected")
                                           : changed > 0 ? QStringLiteral("changed") : QStringLiteral("gone"));
        return out;
    }

    WindowScan windows;
    EnumWindows(enumWindowsProc, reinterpret_cast<LPARAM>(&windows));
    int sent = 0;
    for (const Verified &v : verified)
        for (HWND w : windows.windows[v.pid])
            if (PostMessageW(w, WM_CLOSE, 0, 0)) ++sent;
    if (sent == 0) { closeAll(); out.insert(QStringLiteral("result"), QStringLiteral("nowindow")); return out; }

    // Espera até 8 s que terminem por si. Se não terminarem, o resultado é "still": sem fallback forçado.
    int remaining = 0;
    const DWORD deadline = GetTickCount() + 8000;
    for (;;) {
        remaining = 0;
        for (const Verified &v : verified) if (WaitForSingleObject(v.handle, 0) == WAIT_TIMEOUT) ++remaining;
        if (remaining == 0 || static_cast<int>(deadline - GetTickCount()) <= 0) break;
        Sleep(200);
    }
    closeAll();
    out.insert(QStringLiteral("result"), remaining == 0 ? QStringLiteral("closed") : QStringLiteral("still"));
    out.insert(QStringLiteral("windows"), sent);
    return out;
}

bool enablePrivilege(const wchar_t *name)
{
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &token))
        return false;
    TOKEN_PRIVILEGES tp{};
    tp.PrivilegeCount = 1;
    tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
    const bool lookup = LookupPrivilegeValueW(nullptr, name, &tp.Privileges[0].Luid);
    const bool adjusted = lookup && AdjustTokenPrivileges(token, FALSE, &tp, sizeof(tp), nullptr, nullptr)
                          && GetLastError() == ERROR_SUCCESS;
    CloseHandle(token);
    return adjusted;
}

// Esvazia a lista standby só com privilégios de administrador. Não termina processos.
bool flushStandbyList()
{
    if (!enablePrivilege(SE_PROF_SINGLE_PROCESS_NAME)) return false;
    using NtSetSystemInformationFn = LONG (NTAPI *)(ULONG, PVOID, ULONG);
    const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    if (!ntdll) return false;
    const auto fn = reinterpret_cast<NtSetSystemInformationFn>(GetProcAddress(ntdll, "NtSetSystemInformation"));
    if (!fn) return false;
    constexpr ULONG kSystemMemoryListInformation = 80;
    ULONG command = 4; // MemoryPurgeStandbyList
    return fn(kSystemMemoryListInformation, &command, sizeof(command)) >= 0;
}

QVariantMap trimEligibleWorkingSets(const QStringList &exclusions)
{
    QVariantMap out;
    MEMORYSTATUSEX before{};
    before.dwLength = sizeof before;
    GlobalMemoryStatusEx(&before);

    std::vector<std::string> exclusionStd;
    exclusionStd.reserve(static_cast<size_t>(exclusions.size()));
    for (const QString &item : exclusions)
        exclusionStd.push_back(item.toStdString());

    const std::map<DWORD, QStringList> hosts = serviceHosts();
    DWORD foregroundPid = 0;
    if (HWND fg = GetForegroundWindow()) GetWindowThreadProcessId(fg, &foregroundPid);

    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) {
        out.insert(QStringLiteral("ok"), false);
        out.insert(QStringLiteral("error"), QStringLiteral("Não foi possível enumerar os processos (erro %1).").arg(GetLastError()));
        return out;
    }

    int trimmed = 0, skipped = 0, failed = 0;
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof pe;
    for (BOOL ok = Process32FirstW(snap, &pe); ok; ok = Process32NextW(snap, &pe)) {
        if (pe.th32ProcessID == 0 || pe.th32ProcessID == 4 || pe.th32ProcessID == GetCurrentProcessId()) {
            ++skipped;
            continue;
        }
        if (pe.th32ProcessID == foregroundPid) { ++skipped; continue; }
        HANDLE query = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pe.th32ProcessID);
        if (!query) { ++skipped; continue; }
        const QString name = QString::fromWCharArray(pe.szExeFile);
        const QString path = exePath(query);
        CloseHandle(query);
        const bool serviceHost = hosts.count(pe.th32ProcessID) > 0;
        const bool windowsComponent = !path.isEmpty() && underWindows(path);
        const auto decision = vytrix::memory::canTrimWorkingSet(
            name.toStdString(), path.toStdString(), serviceHost, windowsComponent, exclusionStd);
        if (!decision.allow) { ++skipped; continue; }

        HANDLE trim = OpenProcess(PROCESS_SET_QUOTA | PROCESS_QUERY_INFORMATION, FALSE, pe.th32ProcessID);
        if (!trim) { ++failed; continue; }
        const BOOL emptied = EmptyWorkingSet(trim);
        CloseHandle(trim);
        if (emptied) ++trimmed; else ++failed;
    }
    CloseHandle(snap);

    const bool standby = Elevation::isAdmin() && flushStandbyList();
    MEMORYSTATUSEX after{};
    after.dwLength = sizeof after;
    GlobalMemoryStatusEx(&after);
    const double freedMb = after.ullAvailPhys > before.ullAvailPhys
        ? static_cast<double>(after.ullAvailPhys - before.ullAvailPhys) / kMb : 0.0;

    out.insert(QStringLiteral("ok"), true);
    out.insert(QStringLiteral("trimmed"), trimmed);
    out.insert(QStringLiteral("skipped"), skipped);
    out.insert(QStringLiteral("failed"), failed);
    out.insert(QStringLiteral("standby"), standby);
    out.insert(QStringLiteral("freedMb"), freedMb);
    out.insert(QStringLiteral("availBeforeGb"), static_cast<double>(before.ullAvailPhys) / kGb);
    out.insert(QStringLiteral("availAfterGb"), static_cast<double>(after.ullAvailPhys) / kGb);
    return out;
}

#endif // _WIN32

} // namespace

MemoryManager::MemoryManager(QObject *parent)
    : QObject(parent)
    , m_store(QStringLiteral("VYTRIX"), QStringLiteral("VYTRIX"))
{
    loadSettings();
    m_timer.setInterval(3000);   // sem polling agressivo; só corre com a página aberta
    connect(&m_timer, &QTimer::timeout, this, &MemoryManager::refresh);
    m_routineTimer.setInterval(60000);
    connect(&m_routineTimer, &QTimer::timeout, this, [this] {
        if (!m_autoCleanEnabled) return;
        refresh();
        maybeAutoClean();
    });
    if (m_autoCleanEnabled) m_routineTimer.start();
    connect(&m_scanWatcher, &QFutureWatcher<QVariantMap>::finished, this, [this] {
        const QVariantMap r = m_scanWatcher.result();
        setBusy(false);
        if (!r.value(QStringLiteral("ok")).toBool()) {
            setLastAction(r.value(QStringLiteral("error")).toString());
            return;
        }
        m_total = r.value(QStringLiteral("totalGb")).toDouble();
        m_avail = r.value(QStringLiteral("availGb")).toDouble();
        m_commitUsed = r.value(QStringLiteral("commitUsedGb")).toDouble();
        m_commitLimit = r.value(QStringLiteral("commitLimitGb")).toDouble();
        m_processes = r.value(QStringLiteral("processes")).toList();
        const auto p = vx::net::memoryPressure(100.0 * m_avail / std::max(m_total, 0.001), commitPct());
        m_pressureLevel = p.level;
        m_pressureText = QString::fromStdString(p.text);
        m_updatedAt = QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss"));
        m_hasData = true;
        QVariantMap point;
        point.insert(QStringLiteral("used"), usedPct());
        point.insert(QStringLiteral("commit"), commitPct());
        if (m_history.size() >= kHistoryMax) m_history.removeFirst();
        m_history.push_back(point);
        emit changed();
    });
    connect(&m_closeWatcher, &QFutureWatcher<QVariantMap>::finished, this, [this] {
        const QVariantMap r = m_closeWatcher.result();
        const QString name = r.value(QStringLiteral("name")).toString();
        const QString res = r.value(QStringLiteral("result")).toString();
        QString msg;
        bool ok = false;
        if (res == QLatin1String("closed")) { ok = true; msg = tr("%1 foi encerrada normalmente.").arg(name); }
        else if (res == QLatin1String("still")) msg = tr("%1 continua aberta (pode ter pedido para guardar ficheiros). O VYTRIX não força o fecho.").arg(name);
        else if (res == QLatin1String("nowindow")) msg = tr("%1 não tem uma janela a que se possa pedir o fecho.").arg(name);
        else if (res == QLatin1String("protected")) msg = tr("%1 é um processo protegido e não pode ser fechado pelo VYTRIX.").arg(name);
        else if (res == QLatin1String("gone")) { ok = true; msg = tr("%1 já não estava em execução.").arg(name); }
        else if (res == QLatin1String("changed")) msg = tr("%1 mudou desde a análise (PID reutilizado ou executável diferente). Nada foi fechado; atualiza a lista.").arg(name);
        else msg = tr("Pedido inválido.");
        setLastAction(msg);
        setBusy(false);
        emit operationFinished(ok, tr("RAM Cleaner"), msg);
        QTimer::singleShot(1500, this, [this] { refresh(); });
    });
    connect(&m_cleanWatcher, &QFutureWatcher<QVariantMap>::finished, this, [this] {
        applyCleanResult(m_cleanWatcher.result());
    });
}

MemoryManager::~MemoryManager()
{
    m_timer.stop();
    m_routineTimer.stop();
    m_scanWatcher.waitForFinished();
    m_closeWatcher.waitForFinished();
    m_cleanWatcher.waitForFinished();
}

bool MemoryManager::supported() const
{
#ifdef _WIN32
    return true;
#else
    return false;
#endif
}

bool MemoryManager::isAdmin() const
{
    return Elevation::isAdmin();
}

QString MemoryManager::lastCleanedLabel() const
{
    if (m_lastCleanMs <= 0) return tr("Ainda não foi feita nenhuma limpeza");
    const qint64 minutes = std::max<qint64>(0, (QDateTime::currentMSecsSinceEpoch() - m_lastCleanMs) / 60000);
    if (minutes < 1) return tr("Última limpeza agora mesmo");
    if (minutes == 1) return tr("Última limpeza há 1 minuto");
    if (minutes < 60) return tr("Última limpeza há %1 minutos").arg(minutes);
    const qint64 hours = minutes / 60;
    if (hours == 1) return tr("Última limpeza há 1 hora");
    if (hours < 48) return tr("Última limpeza há %1 horas").arg(hours);
    return tr("Última limpeza em %1").arg(m_lastCleanedAt);
}

QString MemoryManager::lastFreedText() const
{
    if (m_lastCleanMs <= 0) return {};
    if (m_lastFreedMb >= 1024.0)
        return tr("%1 GB libertados").arg(m_lastFreedMb / 1024.0, 0, 'f', 2);
    return tr("%1 MB libertados").arg(m_lastFreedMb, 0, 'f', 0);
}

void MemoryManager::loadSettings()
{
    m_autoCleanEnabled = m_store.value(QStringLiteral("memory/autoClean"), false).toBool();
    const QString trigger = m_store.value(QStringLiteral("memory/autoTrigger"), QStringLiteral("threshold")).toString();
    m_autoCleanTrigger = vytrix::memory::validAutoTrigger(trigger.toStdString()) ? trigger : QStringLiteral("threshold");
    const int minutes = m_store.value(QStringLiteral("memory/autoInterval"), 60).toInt();
    m_autoCleanIntervalMinutes = vytrix::memory::validAutoIntervalMinutes(minutes) ? minutes : 60;
    m_exclusions = m_store.value(QStringLiteral("memory/exclusions")).toStringList();
    m_lastCleanedAt = m_store.value(QStringLiteral("memory/lastCleanedAt")).toString();
    m_lastCleanMs = m_store.value(QStringLiteral("memory/lastCleanMs"), 0).toLongLong();
    m_lastFreedMb = m_store.value(QStringLiteral("memory/lastFreedMb"), 0).toDouble();
}

void MemoryManager::saveSettings() const
{
    QSettings store(QStringLiteral("VYTRIX"), QStringLiteral("VYTRIX"));
    store.setValue(QStringLiteral("memory/autoClean"), m_autoCleanEnabled);
    store.setValue(QStringLiteral("memory/autoTrigger"), m_autoCleanTrigger);
    store.setValue(QStringLiteral("memory/autoInterval"), m_autoCleanIntervalMinutes);
    store.setValue(QStringLiteral("memory/exclusions"), m_exclusions);
    store.setValue(QStringLiteral("memory/lastCleanedAt"), m_lastCleanedAt);
    store.setValue(QStringLiteral("memory/lastCleanMs"), m_lastCleanMs);
    store.setValue(QStringLiteral("memory/lastFreedMb"), m_lastFreedMb);
}

void MemoryManager::setAutoCleanEnabled(bool on)
{
    if (m_autoCleanEnabled == on) return;
    m_autoCleanEnabled = on;
    saveSettings();
    if (on) m_routineTimer.start(); else m_routineTimer.stop();
    emit routineChanged();
}

void MemoryManager::setAutoCleanTrigger(const QString &trigger)
{
    if (!vytrix::memory::validAutoTrigger(trigger.toStdString()) || m_autoCleanTrigger == trigger) return;
    m_autoCleanTrigger = trigger;
    saveSettings();
    emit routineChanged();
}

void MemoryManager::setAutoCleanIntervalMinutes(int minutes)
{
    if (!vytrix::memory::validAutoIntervalMinutes(minutes) || m_autoCleanIntervalMinutes == minutes) return;
    m_autoCleanIntervalMinutes = minutes;
    saveSettings();
    emit routineChanged();
}

bool MemoryManager::addExclusion(const QString &value)
{
    const QString item = value.trimmed();
    if (item.isEmpty()) return false;
    for (const QString &existing : m_exclusions)
        if (existing.compare(item, Qt::CaseInsensitive) == 0) return false;
    m_exclusions << item;
    saveSettings();
    emit exclusionsChanged();
    return true;
}

bool MemoryManager::removeExclusion(const QString &value)
{
    const int before = m_exclusions.size();
    m_exclusions.removeIf([&](const QString &item) { return item.compare(value, Qt::CaseInsensitive) == 0; });
    if (m_exclusions.size() == before) return false;
    saveSettings();
    emit exclusionsChanged();
    return true;
}

void MemoryManager::notifyGamesRunning(int count)
{
    const int previous = m_runningGames;
    m_runningGames = std::max(0, count);
    if (m_autoCleanEnabled && m_autoCleanTrigger == QLatin1String("game") && previous == 0 && m_runningGames > 0)
        cleanRam();
}

void MemoryManager::maybeAutoClean()
{
    if (!m_autoCleanEnabled || m_busy || !m_hasData) return;
    if (m_autoCleanTrigger != QLatin1String("threshold")) return;
    if (usedPct() < 80.0) return;
    const qint64 elapsedMin = m_lastCleanMs > 0
        ? (QDateTime::currentMSecsSinceEpoch() - m_lastCleanMs) / 60000 : m_autoCleanIntervalMinutes;
    if (elapsedMin < m_autoCleanIntervalMinutes) return;
    cleanRam();
}

void MemoryManager::applyCleanResult(const QVariantMap &result)
{
    setBusy(false);
    if (!result.value(QStringLiteral("ok")).toBool()) {
        const QString msg = result.value(QStringLiteral("error")).toString();
        setLastAction(msg);
        emit operationFinished(false, tr("Limpeza de RAM"), msg);
        return;
    }
    m_lastFreedMb = result.value(QStringLiteral("freedMb")).toDouble();
    m_lastCleanMs = QDateTime::currentMSecsSinceEpoch();
    m_lastCleanedAt = QDateTime::currentDateTime().toString(QStringLiteral("dd/MM/yyyy HH:mm"));
    saveSettings();
    emit cleanChanged();
    const int trimmed = result.value(QStringLiteral("trimmed")).toInt();
    const QString freed = lastFreedText();
    QString msg = tr("Working sets aparados em %1 processo(s). %2. Nenhuma aplicação foi fechada.")
                      .arg(trimmed).arg(freed.isEmpty() ? tr("0 MB libertados") : freed);
    if (result.value(QStringLiteral("standby")).toBool())
        msg += tr(" A lista standby foi esvaziada com privilégios de administrador.");
    setLastAction(msg);
    emit operationFinished(true, tr("Limpeza de RAM"), msg);
    QTimer::singleShot(800, this, [this] { refresh(); });
}

void MemoryManager::cleanRam()
{
#ifdef _WIN32
    if (m_cleanWatcher.isRunning() || m_closeWatcher.isRunning() || m_busy) {
        emit operationFinished(false, tr("Limpeza de RAM"), tr("Já existe uma operação em curso."));
        return;
    }
    setBusy(true);
    setLastAction(tr("A aparar working sets de processos elegíveis…"));
    const QStringList exclusions = m_exclusions;
    m_cleanWatcher.setFuture(QtConcurrent::run([exclusions] { return trimEligibleWorkingSets(exclusions); }));
#else
    emit operationFinished(false, tr("Limpeza de RAM"), tr("A limpeza de RAM só está disponível no Windows."));
#endif
}

void MemoryManager::setActive(bool on)
{
    if (m_active == on) return;
    m_active = on;
    if (on) { refresh(); m_timer.start(); }
    else m_timer.stop();
    emit activeChanged();
}

void MemoryManager::setBusy(bool b)
{
    if (m_busy == b) return;
    m_busy = b;
    emit busyChanged();
}

void MemoryManager::setLastAction(const QString &s)
{
    m_lastAction = s;
    emit lastActionChanged();
}

void MemoryManager::refresh()
{
#ifdef _WIN32
    if (m_scanWatcher.isRunning() || m_closeWatcher.isRunning()) return;
    m_scanWatcher.setFuture(QtConcurrent::run([] { return collectSnapshot(); }));
#else
    setLastAction(tr("As métricas de memória só estão disponíveis no Windows."));
#endif
}

void MemoryManager::closeGroup(const QString &groupId)
{
#ifdef _WIN32
    if (m_closeWatcher.isRunning() || m_busy) {
        emit operationFinished(false, tr("RAM Cleaner"), tr("Já existe uma operação em curso."));
        return;
    }
    // Só se atua sobre o que o utilizador viu na última análise (PID + hora de criação + caminho).
    QVariantMap target;
    for (const QVariant &v : std::as_const(m_processes)) {
        const QVariantMap group = v.toMap();
        if (group.value(QStringLiteral("id")).toString() == groupId) { target = group; break; }
    }
    if (target.isEmpty() || !target.value(QStringLiteral("canClose")).toBool()) {
        emit operationFinished(false, tr("RAM Cleaner"), tr("Esta aplicação já não está na lista ou não pode ser fechada. Atualiza a análise."));
        return;
    }
    const QString name = target.value(QStringLiteral("name")).toString();
    const QString path = target.value(QStringLiteral("path")).toString();
    const QVariantList instances = target.value(QStringLiteral("instances")).toList();
    setBusy(true);
    setLastAction(tr("A pedir o encerramento normal de %1…").arg(name));
    m_closeWatcher.setFuture(QtConcurrent::run([name, path, instances] { return closeInstances(name, path, instances); }));
#else
    Q_UNUSED(groupId)
#endif
}

void MemoryManager::cleanOwnTemp()
{
    // Só pastas que pertencem ao VYTRIX; ligações simbólicas nunca são seguidas.
    QStringList roots;
    const QString cache = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    if (!cache.isEmpty()) roots << cache;
    roots << QDir::temp().filePath(QStringLiteral("VYTRIX"));
    qint64 bytes = 0;
    int removed = 0, failed = 0;
    for (const QString &root : roots) {
        QFileInfo info(root);
        if (!info.exists() || !info.isDir() || info.isSymLink()
            || !info.fileName().contains(QStringLiteral("VYTRIX"), Qt::CaseInsensitive)) continue;
        QDirIterator it(root, QDir::Files | QDir::NoSymLinks | QDir::Hidden, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            it.next();
            const qint64 size = it.fileInfo().size();
            if (QFile::remove(it.filePath())) { bytes += size; ++removed; } else ++failed;
        }
    }
    const QString msg = removed == 0 && failed == 0
        ? tr("Não havia ficheiros temporários do VYTRIX para remover.")
        : tr("Removidos %1 ficheiros temporários do VYTRIX (%2 MB).%3")
              .arg(removed).arg(static_cast<double>(bytes) / kMb, 0, 'f', 2)
              .arg(failed ? tr(" %1 não puderam ser removidos (em uso).").arg(failed) : QString());
    setLastAction(msg);
    emit operationFinished(failed == 0, tr("RAM Cleaner"), msg);
}
