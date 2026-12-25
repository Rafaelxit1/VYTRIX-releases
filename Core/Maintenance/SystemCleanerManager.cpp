#include "SystemCleanerManager.h"

#include "MaintenancePolicy.h"
#include "System/Elevation.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QProcessEnvironment>
#include <QStandardPaths>
#include <QUrl>
#include <QDesktopServices>
#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <tlhelp32.h>
#include <winreg.h>
#endif

namespace {
using namespace vytrix::maintenance;

struct TargetDef {
    QString id;
    QString title;
    QString description;
    QString warning;
    QStringList roots;
    QStringList blockingProcesses;
    bool optInOnly = false;
};

struct FileRecord {
    QString path;
    quint64 size = 0;
};

QString localAppData()
{
    return qEnvironmentVariable("LOCALAPPDATA");
}

QString roamingAppData()
{
    return qEnvironmentVariable("APPDATA");
}

bool isReparsePoint(const QString &path)
{
#ifdef _WIN32
    const DWORD attributes = GetFileAttributesW(reinterpret_cast<LPCWSTR>(path.utf16()));
    return attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
#else
    return QFileInfo(path).isSymLink();
#endif
}

QString normalizedPath(const QString &path)
{
    return QDir::cleanPath(QFileInfo(path).absoluteFilePath());
}

bool pathInsideRoot(const QString &root, const QString &candidate)
{
    const QString normalizedRoot = normalizedPath(root);
    const QString normalizedCandidate = normalizedPath(candidate);
    if (normalizedRoot.isEmpty() || normalizedCandidate.isEmpty()) return false;
    const QString prefix = normalizedRoot.endsWith(QDir::separator())
        ? normalizedRoot : normalizedRoot + QDir::separator();
#ifdef _WIN32
    return normalizedCandidate.compare(normalizedRoot, Qt::CaseInsensitive) == 0 ||
           normalizedCandidate.startsWith(prefix, Qt::CaseInsensitive);
#else
    return normalizedCandidate == normalizedRoot || normalizedCandidate.startsWith(prefix);
#endif
}

bool processIsRunning(const QStringList &names)
{
#ifdef _WIN32
    if (names.isEmpty()) return false;
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) return true; // fail closed: do not clean live caches if process state is unknown
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    bool found = false;
    if (Process32FirstW(snapshot, &entry)) {
        do {
            for (const QString &name : names) {
                if (QString::fromWCharArray(entry.szExeFile).compare(name, Qt::CaseInsensitive) == 0) {
                    found = true;
                    break;
                }
            }
            if (found) break;
        } while (Process32NextW(snapshot, &entry));
    } else {
        found = true;
    }
    CloseHandle(snapshot);
    return found;
#else
    Q_UNUSED(names)
    return false;
#endif
}

void addIfDirectory(QStringList &paths, const QString &path)
{
    if (path.isEmpty()) return;
    const QFileInfo info(path);
    if (!info.exists() || !info.isDir() || info.isSymLink() || isReparsePoint(path)) return;
    const QString canonical = info.canonicalFilePath();
    if (canonical.isEmpty()) return;
    for (const QString &existing : paths)
        if (existing.compare(canonical, Qt::CaseInsensitive) == 0) return;
    paths.push_back(canonical);
}

QStringList profileFolders(const QString &root)
{
    QStringList result;
    const QDir dir(root);
    if (!dir.exists() || QFileInfo(root).isSymLink() || isReparsePoint(root)) return result;
    const QFileInfoList entries = dir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks);
    for (const QFileInfo &entry : entries) {
        if (entry.isSymLink() || isReparsePoint(entry.absoluteFilePath())) continue;
        const QString name = entry.fileName();
        if (name == QLatin1String("Default") || name == QLatin1String("default") ||
            name.startsWith(QStringLiteral("Profile ")) || name.contains(QStringLiteral(".default"), Qt::CaseInsensitive))
            result.push_back(entry.absoluteFilePath());
    }
    return result;
}

void addBrowserCacheRoots(QStringList &paths, const QString &profileRoot, bool chromium)
{
    if (chromium) {
        for (const QString &profile : profileFolders(profileRoot)) {
            addIfDirectory(paths, QDir(profile).filePath(QStringLiteral("Cache/Cache_Data")));
            addIfDirectory(paths, QDir(profile).filePath(QStringLiteral("Code Cache")));
            addIfDirectory(paths, QDir(profile).filePath(QStringLiteral("GPUCache")));
        }
    } else {
        const QDir profiles(profileRoot);
        if (!profiles.exists() || QFileInfo(profileRoot).isSymLink() || isReparsePoint(profileRoot)) return;
        const QFileInfoList entries = profiles.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks);
        for (const QFileInfo &entry : entries)
            if (!entry.isSymLink() && !isReparsePoint(entry.absoluteFilePath()))
                addIfDirectory(paths, QDir(entry.absoluteFilePath()).filePath(QStringLiteral("cache2")));
    }
}

QString steamPath()
{
#ifdef _WIN32
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", 0, KEY_QUERY_VALUE | KEY_WOW64_64KEY, &key) != ERROR_SUCCESS)
        return {};
    wchar_t buffer[32768]{};
    DWORD type = 0;
    DWORD bytes = sizeof(buffer);
    const LONG result = RegQueryValueExW(key, L"SteamPath", nullptr, &type,
        reinterpret_cast<LPBYTE>(buffer), &bytes);
    RegCloseKey(key);
    if (result == ERROR_SUCCESS && (type == REG_SZ || type == REG_EXPAND_SZ))
        return QDir::fromNativeSeparators(QString::fromWCharArray(buffer));
#endif
    const QString defaultPath = QStringLiteral("C:/Program Files (x86)/Steam");
    return QDir(defaultPath).exists() ? defaultPath : QString();
}

QVector<TargetDef> buildTargets()
{
    QVector<TargetDef> targets;
    const QString local = localAppData();
    const QString roaming = roamingAppData();

    TargetDef temp;
    temp.id = QStringLiteral("user_temp");
    temp.title = QStringLiteral("Ficheiros temporários do utilizador");
    temp.description = QStringLiteral("Ficheiros temporários com mais de uma hora. Ficheiros recentes ou bloqueados são ignorados.");
    temp.warning = QStringLiteral("O Windows ou aplicações podem voltar a criar estes ficheiros.");
    addIfDirectory(temp.roots, QDir::tempPath());
    targets.push_back(temp);

    TargetDef shader;
    shader.id = QStringLiteral("shader_cache");
    shader.title = QStringLiteral("Caches de shaders");
    shader.description = QStringLiteral("Caches gráficas recriadas automaticamente pelo Windows e pelo driver.");
    shader.warning = QStringLiteral("A primeira execução de alguns jogos pode ter compilação de shaders mais lenta depois da limpeza.");
    addIfDirectory(shader.roots, QDir(local).filePath(QStringLiteral("D3DSCache")));
    addIfDirectory(shader.roots, QDir(local).filePath(QStringLiteral("NVIDIA/DXCache")));
    addIfDirectory(shader.roots, QDir(local).filePath(QStringLiteral("NVIDIA/GLCache")));
    addIfDirectory(shader.roots, QDir(local).filePath(QStringLiteral("AMD/DxCache")));
    addIfDirectory(shader.roots, QDir(local).filePath(QStringLiteral("AMD/DxcCache")));
    targets.push_back(shader);

    TargetDef browsers;
    browsers.id = QStringLiteral("browser_cache");
    browsers.title = QStringLiteral("Caches de browsers");
    browsers.description = QStringLiteral("Só Cache, Code Cache e GPUCache de Chrome, Edge, Opera GX e Firefox. Não toca em cookies, palavras-passe, histórico ou sessões.");
    browsers.warning = QStringLiteral("Fecha os browsers antes de limpar. Se algum estiver aberto, esta categoria é ignorada.");
    browsers.blockingProcesses = {QStringLiteral("chrome.exe"), QStringLiteral("msedge.exe"),
        QStringLiteral("opera.exe"), QStringLiteral("opera_gx.exe"), QStringLiteral("firefox.exe")};
    addBrowserCacheRoots(browsers.roots, QDir(local).filePath(QStringLiteral("Google/Chrome/User Data")), true);
    addBrowserCacheRoots(browsers.roots, QDir(local).filePath(QStringLiteral("Microsoft/Edge/User Data")), true);
    addBrowserCacheRoots(browsers.roots, QDir(roaming).filePath(QStringLiteral("Opera Software/Opera GX Stable")), true);
    addBrowserCacheRoots(browsers.roots, QDir(local).filePath(QStringLiteral("Opera Software/Opera GX Stable")), true);
    // Opera GX stores its Chromium cache directly under the profile root in some builds.
    const QString operaLocal = QDir(local).filePath(QStringLiteral("Opera Software/Opera GX Stable"));
    addIfDirectory(browsers.roots, QDir(operaLocal).filePath(QStringLiteral("Cache")));
    addIfDirectory(browsers.roots, QDir(operaLocal).filePath(QStringLiteral("Code Cache")));
    addIfDirectory(browsers.roots, QDir(operaLocal).filePath(QStringLiteral("GPUCache")));
    addBrowserCacheRoots(browsers.roots, QDir(local).filePath(QStringLiteral("Mozilla/Firefox/Profiles")), false);
    targets.push_back(browsers);

    TargetDef launchers;
    launchers.id = QStringLiteral("launcher_cache");
    launchers.title = QStringLiteral("Caches de launchers");
    launchers.description = QStringLiteral("Caches Web de Steam e Epic Games Launcher. Bibliotecas e ficheiros de jogos não são alterados.");
    launchers.warning = QStringLiteral("Fecha Steam e Epic Games Launcher. A interface poderá demorar a reconstruir a cache.");
    launchers.blockingProcesses = {QStringLiteral("steam.exe"), QStringLiteral("EpicGamesLauncher.exe"),
        QStringLiteral("GalaxyClient.exe"), QStringLiteral("EADesktop.exe"),
        QStringLiteral("UbisoftConnect.exe"), QStringLiteral("Battle.net.exe")};
    const QString steam = steamPath();
    if (!steam.isEmpty()) {
        addIfDirectory(launchers.roots, QDir(steam).filePath(QStringLiteral("htmlcache/Cache")));
        addIfDirectory(launchers.roots, QDir(steam).filePath(QStringLiteral("htmlcache/Code Cache")));
        addIfDirectory(launchers.roots, QDir(steam).filePath(QStringLiteral("htmlcache/GPUCache")));
    }
    const QString epicSaved = QDir(local).filePath(QStringLiteral("EpicGamesLauncher/Saved"));
    const QDir epicDir(epicSaved);
    if (epicDir.exists() && !QFileInfo(epicSaved).isSymLink() && !isReparsePoint(epicSaved)) {
        const QFileInfoList entries = epicDir.entryInfoList({QStringLiteral("webcache*")},
            QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks);
        for (const QFileInfo &entry : entries)
            addIfDirectory(launchers.roots, entry.absoluteFilePath());
    }
    targets.push_back(launchers);

    TargetDef dumps;
    dumps.id = QStringLiteral("crash_dumps");
    dumps.title = QStringLiteral("Relatórios de falhas");
    dumps.description = QStringLiteral("Dumps locais de processos. Só são apagados depois de escolha explícita.");
    dumps.warning = QStringLiteral("Os dumps podem ser úteis para diagnosticar falhas. Esta categoria não está seleccionada por omissão.");
    dumps.optInOnly = true;
    addIfDirectory(dumps.roots, QDir(local).filePath(QStringLiteral("CrashDumps")));
    targets.push_back(dumps);

    return targets;
}

bool collectEligibleFiles(const QString &root, QVector<FileRecord> &files,
                          quint64 &bytes, quint64 &skipped, int maxFiles = 150000)
{
    const QFileInfo rootInfo(root);
    if (!rootInfo.exists() || !rootInfo.isDir() || rootInfo.isSymLink() || isReparsePoint(root)) {
        ++skipped;
        return false;
    }
    const QString canonicalRoot = rootInfo.canonicalFilePath();
    if (canonicalRoot.isEmpty()) { ++skipped; return false; }

    const QDateTime cutoff = QDateTime::currentDateTimeUtc().addSecs(-3600);
    QDirIterator iterator(canonicalRoot, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System,
                          QDirIterator::Subdirectories);
    while (iterator.hasNext()) {
        const QString path = iterator.next();
        const QFileInfo info = iterator.fileInfo();
        if (info.isSymLink() || isReparsePoint(path) || !pathInsideRoot(canonicalRoot, path)) {
            ++skipped;
            continue;
        }
        if (info.isDir()) continue;
        if (!info.isFile() || !info.lastModified().toUTC().isValid() || info.lastModified().toUTC() > cutoff) {
            ++skipped;
            continue;
        }
        files.push_back({info.absoluteFilePath(), static_cast<quint64>(std::max<qint64>(0, info.size()))});
        bytes += static_cast<quint64>(std::max<qint64>(0, info.size()));
        if (files.size() >= maxFiles) return false;
    }
    return true;
}

QVariantList scanTargets(const QVector<TargetDef> &targets)
{
    QVariantList result;
    for (const TargetDef &target : targets) {
        quint64 bytes = 0, skipped = 0;
        QVector<FileRecord> files;
        bool complete = true;
        const bool blocked = processIsRunning(target.blockingProcesses);
        if (!blocked) {
            for (const QString &root : target.roots)
                complete = collectEligibleFiles(root, files, bytes, skipped) && complete;
        }
        QVariantMap entry;
        entry.insert(QStringLiteral("id"), target.id);
        entry.insert(QStringLiteral("title"), target.title);
        entry.insert(QStringLiteral("description"), target.description);
        entry.insert(QStringLiteral("warning"), target.warning);
        entry.insert(QStringLiteral("files"), static_cast<int>(files.size()));
        entry.insert(QStringLiteral("bytes"), QVariant::fromValue<qulonglong>(bytes));
        entry.insert(QStringLiteral("available"), !target.roots.isEmpty());
        entry.insert(QStringLiteral("blocked"), blocked);
        entry.insert(QStringLiteral("skipped"), static_cast<int>(skipped));
        entry.insert(QStringLiteral("complete"), complete);
        entry.insert(QStringLiteral("optInOnly"), target.optInOnly);
        entry.insert(QStringLiteral("selected"), false);
        result.push_back(entry);
    }
    return result;
}

QVariantMap cleanTargets(const QVector<TargetDef> &targets, const QStringList &ids)
{
    quint64 deletedBytes = 0;
    quint64 deletedFiles = 0;
    quint64 skippedFiles = 0;
    QStringList blocked;
    QStringList errors;

    for (const QString &id : ids) {
        const QByteArray idBytes = id.toUtf8();
        if (!isAllowedCleanerTarget(std::string_view(idBytes.constData(), static_cast<std::size_t>(idBytes.size())))) {
            errors << QStringLiteral("Categoria não permitida: %1").arg(id);
            continue;
        }
        auto it = std::find_if(targets.cbegin(), targets.cend(), [&id](const TargetDef &target) { return target.id == id; });
        if (it == targets.cend()) { errors << QStringLiteral("Categoria desconhecida: %1").arg(id); continue; }
        // Cada ID chega aqui apenas por selecção explícita na página; crash dumps
        // nunca são pré-seleccionados e permanecem claramente identificados como opcionais.
        if (processIsRunning(it->blockingProcesses)) { blocked << it->title; continue; }

        for (const QString &root : it->roots) {
            QVector<FileRecord> files;
            quint64 measured = 0, skipped = 0;
            const bool complete = collectEligibleFiles(root, files, measured, skipped);
            skippedFiles += skipped;
            if (!complete) {
                // Nunca apagar um subconjunto quando a análise de uma raiz foi truncada.
                skippedFiles += static_cast<quint64>(std::max<qsizetype>(1, files.size()));
                continue;
            }
            for (const FileRecord &file : files) {
                // Revalida no instante da eliminação: um ficheiro pode ter sido
                // actualizado ou substituído desde a pré-visualização.
                const QFileInfo info(file.path);
                const QDateTime cutoff = QDateTime::currentDateTimeUtc().addSecs(-3600);
                const QDateTime modified = info.lastModified().toUTC();
                if (!info.exists() || info.isSymLink() || isReparsePoint(file.path) ||
                    !pathInsideRoot(root, file.path) || !info.isFile() ||
                    !modified.isValid() || modified > cutoff ||
                    static_cast<quint64>(std::max<qint64>(0, info.size())) != file.size) {
                    ++skippedFiles;
                    continue;
                }
                if (QFile::remove(file.path)) {
                    deletedBytes += file.size;
                    ++deletedFiles;
                } else {
                    ++skippedFiles;
                }
            }
        }
    }

    QVariantMap result;
    result.insert(QStringLiteral("deletedBytes"), QVariant::fromValue<qulonglong>(deletedBytes));
    result.insert(QStringLiteral("deletedFiles"), QVariant::fromValue<qulonglong>(deletedFiles));
    result.insert(QStringLiteral("skippedFiles"), QVariant::fromValue<qulonglong>(skippedFiles));
    result.insert(QStringLiteral("blockedCategories"), blocked);
    result.insert(QStringLiteral("errors"), errors);
    return result;
}

QString systemDismPath()
{
#ifdef _WIN32
    wchar_t systemDir[MAX_PATH + 1]{};
    const UINT length = GetSystemDirectoryW(systemDir, MAX_PATH);
    if (length == 0 || length >= MAX_PATH) return {};
    return QDir(QString::fromWCharArray(systemDir, static_cast<qsizetype>(length))).filePath(QStringLiteral("Dism.exe"));
#else
    return {};
#endif
}

} // namespace

SystemCleanerManager::SystemCleanerManager(QObject *parent) : QObject(parent)
{
    connect(&m_scanWatcher, &QFutureWatcher<QVariantList>::finished, this, [this] {
        m_categories = m_scanWatcher.result();
        updateTotals();
        setBusy(false);
        setStatus(QStringLiteral("Análise concluída. Foram encontrados %1 ficheiro(s) elegível(eis) para limpeza.").arg(m_totalFiles));
        emit categoriesChanged();
    });
    connect(&m_cleanWatcher, &QFutureWatcher<QVariantMap>::finished, this, [this] {
        const QVariantMap result = m_cleanWatcher.result();
        setBusy(false);
        const quint64 files = result.value(QStringLiteral("deletedFiles")).toULongLong();
        const quint64 bytes = result.value(QStringLiteral("deletedBytes")).toULongLong();
        const quint64 skipped = result.value(QStringLiteral("skippedFiles")).toULongLong();
        QStringList details;
        const QStringList blocked = result.value(QStringLiteral("blockedCategories")).toStringList();
        const QStringList errors = result.value(QStringLiteral("errors")).toStringList();
        if (!blocked.isEmpty()) details << QStringLiteral("Categorias ignoradas porque as aplicações estavam abertas: %1.").arg(blocked.join(QStringLiteral(", ")));
        if (!errors.isEmpty()) details << errors.join(QStringLiteral("\n"));
        if (skipped > 0) details << QStringLiteral("%1 ficheiro(s) foram ignorados por estarem recentes, bloqueados ou fora do âmbito seguro.").arg(skipped);
        const QString message = QStringLiteral("Foram removidos %1 ficheiro(s), libertando aproximadamente %2 MB.%3")
            .arg(files).arg(static_cast<double>(bytes) / (1024.0 * 1024.0), 0, 'f', 1)
            .arg(details.isEmpty() ? QString() : QStringLiteral("\n") + details.join(QStringLiteral("\n")));
        setStatus(message);
        emit operationFinished(errors.isEmpty(), QStringLiteral("System Cleaner"), message);
        scan();
    });
    connect(&m_dismProcess, &QProcess::readyReadStandardOutput, this, [this] {
        m_dismOutput += QString::fromLocal8Bit(m_dismProcess.readAllStandardOutput());
        if (m_dismOutput.size() > 20000) m_dismOutput = m_dismOutput.right(20000);
        emit dismOutputChanged();
    });
    connect(&m_dismProcess, &QProcess::readyReadStandardError, this, [this] {
        m_dismOutput += QString::fromLocal8Bit(m_dismProcess.readAllStandardError());
        if (m_dismOutput.size() > 20000) m_dismOutput = m_dismOutput.right(20000);
        emit dismOutputChanged();
    });
    connect(&m_dismProcess, &QProcess::finished, this, [this](int exitCode, QProcess::ExitStatus exitStatus) {
        m_dismBusy = false;
        emit dismBusyChanged();
        const bool success = exitStatus == QProcess::NormalExit && exitCode == 0;
        const QString title = m_dismTitle;
        const QString message = success
            ? QStringLiteral("A operação DISM terminou com sucesso. Consulta o resultado abaixo.")
            : QStringLiteral("A operação DISM terminou com erro (%1). Consulta o registo abaixo.").arg(exitCode);
        setStatus(message);
        emit operationFinished(success, title, message);
    });
    connect(&m_dismProcess, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
        if (m_dismBusy && m_dismProcess.state() == QProcess::NotRunning) {
            m_dismBusy = false;
            emit dismBusyChanged();
            const QString message = QStringLiteral("Não foi possível iniciar o DISM: %1").arg(m_dismProcess.errorString());
            setStatus(message);
            emit operationFinished(false, m_dismTitle, message);
        }
    });
    scan();
}

bool SystemCleanerManager::isAdmin() const
{
    return Elevation::isAdmin();
}

void SystemCleanerManager::setBusy(bool value)
{
    if (m_busy == value) return;
    m_busy = value;
    emit busyChanged();
}

void SystemCleanerManager::setStatus(const QString &value)
{
    if (m_status == value) return;
    m_status = value;
    emit statusChanged();
}

void SystemCleanerManager::updateTotals()
{
    m_totalBytes = 0;
    m_totalFiles = 0;
    for (const QVariant &value : m_categories) {
        const QVariantMap item = value.toMap();
        m_totalBytes += item.value(QStringLiteral("bytes")).toULongLong();
        m_totalFiles += item.value(QStringLiteral("files")).toInt();
    }
}

void SystemCleanerManager::scan()
{
    if (m_busy || m_dismBusy) return;
    const QVector<TargetDef> targets = buildTargets();
    setBusy(true);
    setStatus(QStringLiteral("A analisar apenas pastas de cache conhecidas…"));
    m_scanWatcher.setFuture(QtConcurrent::run([targets] { return scanTargets(targets); }));
}

void SystemCleanerManager::cleanSelected(const QStringList &targetIds)
{
    if (m_busy || m_dismBusy) return;
    if (targetIds.isEmpty()) {
        emit operationFinished(false, QStringLiteral("System Cleaner"), QStringLiteral("Selecciona pelo menos uma categoria depois de rever a pré-visualização."));
        return;
    }
    for (const QString &id : targetIds) {
        const QByteArray bytes = id.toUtf8();
        if (!vytrix::maintenance::isAllowedCleanerTarget(std::string_view(bytes.constData(), static_cast<std::size_t>(bytes.size())))) {
            emit operationFinished(false, QStringLiteral("System Cleaner"), QStringLiteral("Foi recebida uma categoria fora da lista permitida."));
            return;
        }
    }
    const QVector<TargetDef> targets = buildTargets();
    setBusy(true);
    setStatus(QStringLiteral("A remover apenas ficheiros elegíveis das categorias seleccionadas…"));
    m_cleanWatcher.setFuture(QtConcurrent::run([targets, targetIds] { return cleanTargets(targets, targetIds); }));
}

void SystemCleanerManager::startDism(const QStringList &arguments, const QString &title)
{
    if (m_busy || m_dismBusy || m_dismProcess.state() != QProcess::NotRunning) return;
    const QString program = systemDismPath();
    if (program.isEmpty() || !QFileInfo::exists(program)) {
        emit operationFinished(false, title, QStringLiteral("Dism.exe não foi encontrado na pasta System32."));
        return;
    }
    m_dismTitle = title;
    m_dismOutput.clear();
    emit dismOutputChanged();
    m_dismProcess.setProgram(program);
    m_dismProcess.setArguments(arguments);
    m_dismProcess.setWorkingDirectory(QDir::tempPath());
    m_dismProcess.setProcessChannelMode(QProcess::SeparateChannels);
    m_dismBusy = true;
    emit dismBusyChanged();
    m_dismProcess.start(); // direct process invocation; no shell, cmd.exe or PowerShell
    if (!m_dismProcess.waitForStarted(3000)) {
        m_dismBusy = false;
        emit dismBusyChanged();
        const QString message = QStringLiteral("Não foi possível iniciar o DISM: %1").arg(m_dismProcess.errorString());
        setStatus(message);
        emit operationFinished(false, title, message);
    }
}

bool SystemCleanerManager::analyzeComponentStore()
{
#ifdef _WIN32
    if (m_busy || m_dismBusy) return false;
    startDism({QStringLiteral("/Online"), QStringLiteral("/Cleanup-Image"), QStringLiteral("/AnalyzeComponentStore")},
              QStringLiteral("Análise do Component Store"));
    return m_dismBusy;
#else
    emit operationFinished(false, QStringLiteral("DISM"), QStringLiteral("Disponível apenas no Windows."));
    return false;
#endif
}

bool SystemCleanerManager::startComponentCleanup()
{
#ifdef _WIN32
    if (m_busy || m_dismBusy) return false;
    if (!isAdmin()) {
        emit operationFinished(false, QStringLiteral("Limpeza de componentes Windows"),
            QStringLiteral("Esta operação exige administrador. Reinicia o VYTRIX como administrador e volta a tentar."));
        return false;
    }
    if (m_busy || m_dismBusy) return false;
    startDism({QStringLiteral("/Online"), QStringLiteral("/Cleanup-Image"), QStringLiteral("/StartComponentCleanup")},
              QStringLiteral("Limpeza do Component Store"));
    return m_dismBusy;
#else
    emit operationFinished(false, QStringLiteral("DISM"), QStringLiteral("Disponível apenas no Windows."));
    return false;
#endif
}

void SystemCleanerManager::openStorageSense()
{
    QDesktopServices::openUrl(QUrl(QStringLiteral("ms-settings:storagepolicies")));
}
