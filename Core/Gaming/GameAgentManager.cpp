#include "GameAgentManager.h"

#include "GameAgentPolicy.h"
#include "GameLibraryPolicy.h"
#include "System/SystemOperations.h"

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QProcess>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QSet>
#include <QTimer>
#include <QUrl>
#include <QUuid>
#include <QVariantMap>

#include <algorithm>
#include <utility>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <tlhelp32.h>
#include <string>
#include <vector>
#endif

namespace {

#ifdef _WIN32
constexpr wchar_t kGpuPreferenceKey[] = L"Software\\Microsoft\\DirectX\\UserGpuPreferences";

QString win32Error(DWORD error)
{
    wchar_t *buffer = nullptr;
    const DWORD chars = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
                                       FORMAT_MESSAGE_IGNORE_INSERTS,
                                       nullptr, error, 0, reinterpret_cast<LPWSTR>(&buffer), 0, nullptr);
    const QString message = chars && buffer
        ? QString::fromWCharArray(buffer, static_cast<qsizetype>(chars)).trimmed()
        : QStringLiteral("Erro do Windows %1").arg(error);
    if (buffer) LocalFree(buffer);
    return message;
}

quint64 fileTimeValue(const FILETIME &time)
{
    return (static_cast<quint64>(time.dwHighDateTime) << 32)
         | static_cast<quint64>(time.dwLowDateTime);
}

struct ProcessQuery {
    QString imagePath;
    quint64 creationTime = 0;
    DWORD priorityClass = 0;
    DWORD error = ERROR_SUCCESS;
};

ProcessQuery queryProcess(DWORD pid, DWORD access)
{
    ProcessQuery result;
    HANDLE process = OpenProcess(access, FALSE, pid);
    if (!process) {
        result.error = GetLastError();
        return result;
    }

    std::vector<wchar_t> path(32768, L'\0');
    DWORD size = static_cast<DWORD>(path.size());
    FILETIME creation{}, exit{}, kernel{}, user{};
    const BOOL gotPath = QueryFullProcessImageNameW(process, 0, path.data(), &size);
    const BOOL gotTimes = GetProcessTimes(process, &creation, &exit, &kernel, &user);
    const DWORD priority = GetPriorityClass(process);
    if (gotPath && size > 0)
        result.imagePath = QDir::cleanPath(QString::fromWCharArray(path.data(), static_cast<qsizetype>(size)));
    if (gotTimes)
        result.creationTime = fileTimeValue(creation);
    result.priorityClass = priority;
    result.error = (gotPath && gotTimes) ? ERROR_SUCCESS : GetLastError();
    CloseHandle(process);
    return result;
}

QString normalizedWindowsPath(const QString &path)
{
    return QDir::cleanPath(QFileInfo(path).absoluteFilePath()).toCaseFolded();
}

bool readGpuRegistryValue(const QString &exePath, bool *exists, DWORD *type, QByteArray *data, QString *error)
{
    if (exists) *exists = false;
    if (type) *type = REG_NONE;
    if (data) data->clear();

    HKEY key = nullptr;
    LONG rc = RegOpenKeyExW(HKEY_CURRENT_USER, kGpuPreferenceKey, 0,
                            KEY_QUERY_VALUE | KEY_WOW64_64KEY, &key);
    if (rc == ERROR_FILE_NOT_FOUND) return true;
    if (rc != ERROR_SUCCESS) {
        if (error) *error = win32Error(static_cast<DWORD>(rc));
        return false;
    }

    const std::wstring valueName = QFileInfo(exePath).absoluteFilePath().toStdWString();
    DWORD valueType = 0;
    DWORD bytes = 0;
    rc = RegQueryValueExW(key, valueName.c_str(), nullptr, &valueType, nullptr, &bytes);
    if (rc == ERROR_FILE_NOT_FOUND) {
        RegCloseKey(key);
        return true;
    }
    if (rc != ERROR_SUCCESS || bytes > 64 * 1024) {
        RegCloseKey(key);
        if (error) *error = rc == ERROR_SUCCESS
            ? QStringLiteral("O valor de preferência gráfica excede o limite de segurança.")
            : win32Error(static_cast<DWORD>(rc));
        return false;
    }

    QByteArray value(static_cast<qsizetype>(bytes), Qt::Uninitialized);
    rc = RegQueryValueExW(key, valueName.c_str(), nullptr, &valueType,
                          reinterpret_cast<LPBYTE>(value.data()), &bytes);
    RegCloseKey(key);
    if (rc != ERROR_SUCCESS) {
        if (error) *error = win32Error(static_cast<DWORD>(rc));
        return false;
    }
    value.resize(static_cast<qsizetype>(bytes));
    if (exists) *exists = true;
    if (type) *type = valueType;
    if (data) *data = value;
    return true;
}

bool writeGpuRegistryValue(const QString &exePath, DWORD type, const QByteArray &data, QString *error)
{
    HKEY key = nullptr;
    DWORD disposition = 0;
    LONG rc = RegCreateKeyExW(HKEY_CURRENT_USER, kGpuPreferenceKey, 0, nullptr, 0,
                              KEY_SET_VALUE | KEY_QUERY_VALUE | KEY_WOW64_64KEY,
                              nullptr, &key, &disposition);
    Q_UNUSED(disposition)
    if (rc != ERROR_SUCCESS) {
        if (error) *error = win32Error(static_cast<DWORD>(rc));
        return false;
    }
    const std::wstring valueName = QFileInfo(exePath).absoluteFilePath().toStdWString();
    rc = RegSetValueExW(key, valueName.c_str(), 0, type,
                        reinterpret_cast<const BYTE *>(data.constData()), static_cast<DWORD>(data.size()));
    RegCloseKey(key);
    if (rc != ERROR_SUCCESS) {
        if (error) *error = win32Error(static_cast<DWORD>(rc));
        return false;
    }
    return true;
}

bool deleteGpuRegistryValue(const QString &exePath, QString *error)
{
    HKEY key = nullptr;
    LONG rc = RegOpenKeyExW(HKEY_CURRENT_USER, kGpuPreferenceKey, 0,
                            KEY_SET_VALUE | KEY_WOW64_64KEY, &key);
    if (rc == ERROR_FILE_NOT_FOUND) return true;
    if (rc != ERROR_SUCCESS) {
        if (error) *error = win32Error(static_cast<DWORD>(rc));
        return false;
    }
    const std::wstring valueName = QFileInfo(exePath).absoluteFilePath().toStdWString();
    rc = RegDeleteValueW(key, valueName.c_str());
    RegCloseKey(key);
    if (rc == ERROR_FILE_NOT_FOUND) return true;
    if (rc != ERROR_SUCCESS) {
        if (error) *error = win32Error(static_cast<DWORD>(rc));
        return false;
    }
    return true;
}
#endif

QString gameIdForKnown(const vx::gaming::KnownGame &game)
{
    return QStringLiteral("builtin:") + QString::fromUtf8(game.id.data(), static_cast<qsizetype>(game.id.size()));
}

QString gameTitleForKnown(const vx::gaming::KnownGame &game)
{
    return QString::fromUtf8(game.title.data(), static_cast<qsizetype>(game.title.size()));
}

QString priorityLabel(const QString &priority)
{
    return priority == QLatin1String("above_normal")
        ? QStringLiteral("Acima do normal") : QStringLiteral("Normal");
}

} // namespace

GameAgentManager::GameAgentManager(const QString &stateFile, SystemOperations *systemOperations, QObject *parent)
    : QObject(parent), m_stateFile(stateFile), m_systemOperations(systemOperations)
{
    if (!loadState()) {
        m_stateReady = false;
        setStatus(QStringLiteral("O estado do Game Agent não pôde ser validado. As alterações automáticas estão bloqueadas."));
    }

#ifdef _WIN32
    // Se uma execução anterior foi interrompida durante a escrita de uma preferência,
    // o snapshot pendente é sempre reposto antes de permitir novas alterações.
    if (m_stateReady) {
        bool recoveredAny = false;
        for (qsizetype i = 0; i < m_customGames.size(); ++i) {
            QJsonObject game = m_customGames.at(i).toObject();
            if (!game.value(QStringLiteral("gpuPendingRestore")).toBool()) continue;
            QString error;
            if (restoreGpuPreference(game, &error)) {
                game.insert(QStringLiteral("gpuPreferenceEnabled"), false);
                game.insert(QStringLiteral("gpuPendingRestore"), false);
                game.insert(QStringLiteral("gpuSnapshotValid"), false);
                game.remove(QStringLiteral("gpuOriginalExists"));
                game.remove(QStringLiteral("gpuOriginalType"));
                game.remove(QStringLiteral("gpuOriginalData"));
                m_customGames[i] = game;
                recoveredAny = true;
            } else {
                setStatus(QStringLiteral("Recuperação de preferência gráfica pendente: %1").arg(error));
            }
        }
        if (recoveredAny) saveState();
    }
#endif

    m_pollTimer.setInterval(1800);
    connect(&m_pollTimer, &QTimer::timeout, this, &GameAgentManager::refresh);
    m_pollTimer.start();
    refresh();
}

GameAgentManager::~GameAgentManager()
{
    m_pollTimer.stop();
    restoreAllRuntimePriorities();
    managePowerPlan(0);
}

QString GameAgentManager::gpuPreferenceInfo() const
{
#ifdef _WIN32
    return QStringLiteral("Preferência gráfica do Windows por executável. É persistente até ser desactivada e só é lida no próximo arranque; não altera definições internas NVIDIA/AMD/Intel.");
#else
    return QStringLiteral("Preferência gráfica disponível apenas no Windows.");
#endif
}

QString GameAgentManager::normalizedPath(const QString &path) const
{
#ifdef _WIN32
    return normalizedWindowsPath(path);
#else
    return QDir::cleanPath(QFileInfo(path).absoluteFilePath()).toCaseFolded();
#endif
}

int GameAgentManager::customGameIndex(const QString &gameId) const
{
    for (qsizetype i = 0; i < m_customGames.size(); ++i) {
        if (m_customGames.at(i).toObject().value(QStringLiteral("id")).toString() == gameId)
            return static_cast<int>(i);
    }
    return -1;
}

bool GameAgentManager::validateState(const QJsonObject &root, QString *error) const
{
    if (root.value(QStringLiteral("schema")).toInt(-1) != 1) {
        if (error) *error = QStringLiteral("Versão de estado desconhecida.");
        return false;
    }
    const QJsonArray games = root.value(QStringLiteral("games")).toArray();
    if (games.size() > 128) {
        if (error) *error = QStringLiteral("O catálogo contém demasiados jogos.");
        return false;
    }
    QSet<QString> ids;
    for (const QJsonValue &value : games) {
        if (!value.isObject()) {
            if (error) *error = QStringLiteral("Entrada de jogo inválida.");
            return false;
        }
        const QJsonObject game = value.toObject();
        const QString id = game.value(QStringLiteral("id")).toString();
        const QString name = game.value(QStringLiteral("name")).toString();
        const QString path = game.value(QStringLiteral("exePath")).toString();
        if (!id.startsWith(QStringLiteral("custom-")) || id.size() > 80 || ids.contains(id) ||
            name.trimmed().isEmpty() || name.size() > 80 ||
            !vx::gaming::isValidExecutablePath(path.toStdString())) {
            if (error) *error = QStringLiteral("Uma entrada de jogo contém identificadores, nomes ou caminhos inválidos.");
            return false;
        }
        if (!vx::gaming::isAllowedPriority(game.value(QStringLiteral("priority")).toString("normal").toStdString())) {
            if (error) *error = QStringLiteral("Uma entrada contém uma prioridade de processo não permitida.");
            return false;
        }
        if (game.value(QStringLiteral("gpuSnapshotValid")).toBool()) {
            const QByteArray original = QByteArray::fromBase64(game.value(QStringLiteral("gpuOriginalData")).toString().toLatin1());
            const bool originalExists = game.value(QStringLiteral("gpuOriginalExists")).toBool(false);
            if (original.size() > 64 * 1024 || game.value(QStringLiteral("gpuOriginalType")).toInt(-1) < 0 ||
                game.value(QStringLiteral("gpuOriginalType")).toInt(-1) > 11 ||
                (!originalExists && !original.isEmpty())) {
                if (error) *error = QStringLiteral("O snapshot de preferência gráfica é inválido.");
                return false;
            }
        } else if (game.value(QStringLiteral("gpuPendingRestore")).toBool() ||
                   game.value(QStringLiteral("gpuPreferenceEnabled")).toBool()) {
            if (error) *error = QStringLiteral("Uma preferência gráfica activa não tem snapshot de restauro.");
            return false;
        }
        ids.insert(id);
    }

    const QJsonArray sessions = root.value(QStringLiteral("activeSessions")).toArray();
    if (sessions.size() > 64) {
        if (error) *error = QStringLiteral("O registo de sessões activas excede o limite de segurança.");
        return false;
    }
    for (const QJsonValue &value : sessions) {
        if (!value.isObject()) {
            if (error) *error = QStringLiteral("Registo de sessão inválido.");
            return false;
        }
        const QJsonObject session = value.toObject();
        const QString sessionGameId = session.value(QStringLiteral("gameId")).toString();
        const QString sessionPath = session.value(QStringLiteral("imagePath")).toString();
        bool creationOk = false;
        const quint64 creation = session.value(QStringLiteral("creationTime")).toString().toULongLong(&creationOk);
        const bool validBuiltin = sessionGameId.startsWith(QStringLiteral("builtin:")) &&
            vx::gaming::isKnownGameId(sessionGameId.mid(QStringLiteral("builtin:").size()).toStdString());
        if ((!ids.contains(sessionGameId) && !validBuiltin) ||
            !vx::gaming::isValidExecutablePath(sessionPath.toStdString()) ||
            session.value(QStringLiteral("processId")).toInt(0) <= 0 ||
            !creationOk || creation == 0 ||
            session.value(QStringLiteral("originalPriority")).toDouble(0) <= 0 ||
            session.value(QStringLiteral("originalPriority")).toDouble(0) > 0xFFFFFFFFu) {
            if (error) *error = QStringLiteral("O registo de sessão contém dados fora dos limites permitidos.");
            return false;
        }
    }
    const QJsonObject profiles = root.value(QStringLiteral("profiles")).toObject();
    if (profiles.size() > 256) {
        if (error) *error = QStringLiteral("Existem demasiadas configurações de jogos.");
        return false;
    }
    for (auto it = profiles.constBegin(); it != profiles.constEnd(); ++it) {
        const bool validBuiltin = it.key().startsWith(QStringLiteral("builtin:")) &&
            vx::gaming::isKnownGameId(it.key().mid(QStringLiteral("builtin:").size()).toStdString());
        const bool validCustom = ids.contains(it.key());
        if (!validBuiltin && !validCustom) {
            if (error) *error = QStringLiteral("Foi encontrado um ID de perfil não autorizado.");
            return false;
        }
        if (!it.value().isObject() || !vx::gaming::isAllowedPriority(
                it.value().toObject().value(QStringLiteral("priority")).toString("normal").toStdString())) {
            if (error) *error = QStringLiteral("Foi encontrada uma prioridade de jogo não permitida.");
            return false;
        }
    }
    return true;
}

bool GameAgentManager::loadState()
{
    QFile file(m_stateFile);
    if (!file.exists()) {
        m_customGames = {};
        m_gameProfiles = {};
        m_autoApply = false;
        m_useGamePowerPlan = false;
        m_ownedPowerPlan = false;
        if (!saveState(&m_stateError)) {
            if (m_stateError.isEmpty())
                m_stateError = QStringLiteral("Não foi possível criar o ficheiro inicial do Game Agent.");
            return false;
        }
        return true;
    }
    if (!file.open(QIODevice::ReadOnly)) {
        m_stateError = QStringLiteral("Não foi possível ler %1: %2").arg(m_stateFile, file.errorString());
        return false;
    }
    QJsonParseError parse{};
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parse);
    file.close();
    if (parse.error != QJsonParseError::NoError || !document.isObject()) {
        m_stateError = QStringLiteral("O ficheiro de estado não contém JSON válido: %1").arg(parse.errorString());
        return false;
    }
    const QJsonObject root = document.object();
    if (!validateState(root, &m_stateError)) return false;

    m_customGames = root.value(QStringLiteral("games")).toArray();
    m_gameProfiles = root.value(QStringLiteral("profiles")).toObject();
    m_autoApply = root.value(QStringLiteral("autoApply")).toBool(false);
    m_useGamePowerPlan = root.value(QStringLiteral("useGamePowerPlan")).toBool(false);
    m_ownedPowerPlan = root.value(QStringLiteral("ownedPowerPlan")).toBool(false);

    const QJsonArray sessions = root.value(QStringLiteral("activeSessions")).toArray();
    for (const QJsonValue &value : sessions) {
        const QJsonObject object = value.toObject();
        ActiveSession session;
        session.gameId = object.value(QStringLiteral("gameId")).toString();
        session.imagePath = object.value(QStringLiteral("imagePath")).toString();
        session.processId = static_cast<quint32>(object.value(QStringLiteral("processId")).toInt());
        session.creationTime = object.value(QStringLiteral("creationTime")).toString().toULongLong();
        session.originalPriority = static_cast<quint32>(object.value(QStringLiteral("originalPriority")).toDouble());
        if (session.processId && session.creationTime && session.originalPriority)
            m_activeSessions << session;
    }
    return true;
}

bool GameAgentManager::saveState(QString *error) const
{
    if (!m_stateReady) {
        if (error) *error = m_stateError.isEmpty() ? QStringLiteral("O estado não foi validado.") : m_stateError;
        return false;
    }
    QJsonObject root;
    root.insert(QStringLiteral("schema"), 1);
    root.insert(QStringLiteral("updatedUtc"), QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs));
    root.insert(QStringLiteral("games"), m_customGames);
    root.insert(QStringLiteral("profiles"), m_gameProfiles);
    root.insert(QStringLiteral("autoApply"), m_autoApply);
    root.insert(QStringLiteral("useGamePowerPlan"), m_useGamePowerPlan);
    root.insert(QStringLiteral("ownedPowerPlan"), m_ownedPowerPlan);

    QJsonArray sessions;
    for (const ActiveSession &session : m_activeSessions) {
        QJsonObject object;
        object.insert(QStringLiteral("gameId"), session.gameId);
        object.insert(QStringLiteral("imagePath"), session.imagePath);
        object.insert(QStringLiteral("processId"), static_cast<int>(session.processId));
        object.insert(QStringLiteral("creationTime"), QString::number(session.creationTime));
        object.insert(QStringLiteral("originalPriority"), static_cast<double>(session.originalPriority));
        sessions.append(object);
    }
    root.insert(QStringLiteral("activeSessions"), sessions);

    const QFileInfo target(m_stateFile);
    if (!QDir().mkpath(target.absolutePath())) {
        if (error) *error = QStringLiteral("Não foi possível criar a pasta de estado.");
        return false;
    }
    QSaveFile file(m_stateFile);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error) *error = file.errorString();
        return false;
    }
    const QByteArray bytes = QJsonDocument(root).toJson(QJsonDocument::Indented);
    if (file.write(bytes) != bytes.size() || !file.commit()) {
        if (error) *error = file.errorString();
        return false;
    }
    return true;
}

QString GameAgentManager::priorityForGame(const QString &gameId) const
{
    return m_gameProfiles.value(gameId).toObject().value(QStringLiteral("priority")).toString(QStringLiteral("normal"));
}

QVariantMap GameAgentManager::gameMap(const QString &gameId, const QString &name, const QString &imageName,
                                      const QString &imagePath, bool builtin, const ProcessInfo *process) const
{
    QVariantMap item;
    item.insert(QStringLiteral("id"), gameId);
    item.insert(QStringLiteral("name"), name);
    item.insert(QStringLiteral("imageName"), imageName);
    item.insert(QStringLiteral("imagePath"), imagePath);
    item.insert(QStringLiteral("builtin"), builtin);
    item.insert(QStringLiteral("detected"), process != nullptr);
    item.insert(QStringLiteral("processId"), process ? static_cast<int>(process->processId) : 0);
    item.insert(QStringLiteral("priority"), priorityForGame(gameId));
    item.insert(QStringLiteral("priorityLabel"), priorityLabel(priorityForGame(gameId)));
    item.insert(QStringLiteral("priorityApplied"), process ? process->priorityApplied : false);
    item.insert(QStringLiteral("note"), process ? process->note : QString());

    const int customIndex = customGameIndex(gameId);
    const bool custom = customIndex >= 0;
    item.insert(QStringLiteral("custom"), custom);
    item.insert(QStringLiteral("launchable"), custom && QFileInfo::exists(imagePath));
    item.insert(QStringLiteral("gpuPreferenceAvailable"), custom && !imagePath.isEmpty() && QFileInfo::exists(imagePath));
    if (custom) {
        const QJsonObject game = m_customGames.at(customIndex).toObject();
        item.insert(QStringLiteral("gpuPreferenceEnabled"), game.value(QStringLiteral("gpuPreferenceEnabled")).toBool(false));
    } else {
        item.insert(QStringLiteral("gpuPreferenceEnabled"), false);
    }
    item.insert(QStringLiteral("gpuHint"), QStringLiteral("A preferência de GPU do Windows aplica-se no próximo arranque do jogo."));
    return item;
}

namespace {

QString readTextFile(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    return QString::fromUtf8(file.readAll());
}

QString firstExisting(const std::vector<std::string> &candidates)
{
    for (const auto &candidate : candidates) {
        const QString path = QDir::fromNativeSeparators(QString::fromStdString(candidate));
        if (QFileInfo::exists(path)) return path;
    }
    return {};
}

QString findExecutableNamed(const QString &root, const QStringList &names)
{
    if (root.isEmpty() || !QDir(root).exists()) return {};
    QDirIterator it(root, names, QDir::Files, QDirIterator::Subdirectories);
    int visited = 0;
    while (it.hasNext() && visited < 400) {
        ++visited;
        const QString path = it.next();
        if (QFileInfo(path).isFile()) return path;
    }
    return {};
}

QString launcherLabel(const QString &launcher)
{
    if (launcher == QLatin1String("steam")) return QStringLiteral("Steam");
    if (launcher == QLatin1String("epic")) return QStringLiteral("Epic Games");
    if (launcher == QLatin1String("riot")) return QStringLiteral("Riot Games");
    return QStringLiteral("Adicionado");
}

} // namespace

void GameAgentManager::scanInstalledLibraries()
{
    QVariantList discovered;
    QSet<QString> seenIds;
    QSet<QString> seenNames;

    auto appendGame = [&](QVariantMap item) {
        const QString id = item.value(QStringLiteral("id")).toString();
        const QString nameKey = item.value(QStringLiteral("name")).toString().toCaseFolded();
        if (id.isEmpty() || seenIds.contains(id) || seenNames.contains(nameKey)) return;
        seenIds.insert(id);
        seenNames.insert(nameKey);
        discovered << item;
    };

#ifdef _WIN32
    {
        QSettings steam(QStringLiteral("HKEY_CURRENT_USER\\Software\\Valve\\Steam"), QSettings::NativeFormat);
        m_steamRoot = QDir::fromNativeSeparators(steam.value(QStringLiteral("SteamPath")).toString());
    }
#endif
    if (m_steamRoot.isEmpty())
        m_steamRoot = QDir::fromNativeSeparators(qEnvironmentVariable("STEAM_DIR"));
    if (m_steamRoot.isEmpty()) {
        const QString fallback = QStringLiteral("C:/Program Files (x86)/Steam");
        if (QDir(fallback).exists()) m_steamRoot = fallback;
    }
    if (!m_steamRoot.isEmpty()) {
        const QString steamExe = m_steamRoot + QStringLiteral("/steam.exe");
        if (QFileInfo::exists(steamExe)) m_steamExe = steamExe;
        QStringList libraries;
        libraries << m_steamRoot;
        const QString vdf = readTextFile(m_steamRoot + QStringLiteral("/steamapps/libraryfolders.vdf"));
        for (const auto &path : vytrix::games::parseSteamLibraryFolders(vdf.toStdString()))
            libraries << QDir::fromNativeSeparators(QString::fromStdString(path));
        libraries.removeDuplicates();
        for (const QString &library : libraries) {
            const QDir apps(library + QStringLiteral("/steamapps"));
            const QStringList manifests = apps.entryList({QStringLiteral("appmanifest_*.acf")}, QDir::Files);
            for (const QString &manifest : manifests) {
                vytrix::games::DiscoveredGame parsed;
                if (!vytrix::games::parseSteamAppManifest(readTextFile(apps.filePath(manifest)).toStdString(), &parsed))
                    continue;
                QVariantMap item;
                item.insert(QStringLiteral("id"), QString::fromStdString(parsed.id));
                item.insert(QStringLiteral("name"), QString::fromStdString(parsed.name));
                item.insert(QStringLiteral("launcher"), QStringLiteral("steam"));
                item.insert(QStringLiteral("launchId"), QString::fromStdString(parsed.launchId));
                const QString install = library + QStringLiteral("/steamapps/common/") + QString::fromStdString(parsed.installDir);
                item.insert(QStringLiteral("installDir"), install);
                QStringList exeNames;
                for (const auto &known : vx::gaming::kKnownGames) {
                    if (QString::fromUtf8(known.title.data(), static_cast<qsizetype>(known.title.size()))
                            .compare(QString::fromStdString(parsed.name), Qt::CaseInsensitive) == 0) {
                        for (const auto processName : known.processNames)
                            if (!processName.empty())
                                exeNames << QString::fromUtf8(processName.data(), static_cast<qsizetype>(processName.size()));
                    }
                }
                QString exe = findExecutableNamed(install, exeNames);
                item.insert(QStringLiteral("executable"), exe);
                const QString cover = firstExisting(vytrix::games::steamCoverCandidates(
                    m_steamRoot.toStdString(), parsed.launchId));
                item.insert(QStringLiteral("coverPath"), cover);
                appendGame(item);
            }
        }
    }

    const QString epicManifests = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
        + QStringLiteral("/Epic/EpicGamesLauncher/Data/Manifests");
    const QDir epicDir(epicManifests);
    if (epicDir.exists()) {
        const QStringList items = epicDir.entryList({QStringLiteral("*.item")}, QDir::Files);
        for (const QString &file : items) {
            vytrix::games::DiscoveredGame parsed;
            if (!vytrix::games::parseEpicManifest(readTextFile(epicDir.filePath(file)).toStdString(), &parsed))
                continue;
            QVariantMap item;
            item.insert(QStringLiteral("id"), QString::fromStdString(parsed.id));
            item.insert(QStringLiteral("name"), QString::fromStdString(parsed.name));
            item.insert(QStringLiteral("launcher"), QStringLiteral("epic"));
            item.insert(QStringLiteral("launchId"), QString::fromStdString(parsed.launchId));
            item.insert(QStringLiteral("installDir"), QDir::fromNativeSeparators(QString::fromStdString(parsed.installDir)));
            QString exe = QDir::fromNativeSeparators(QString::fromStdString(parsed.executable));
            if (!exe.isEmpty() && !QFileInfo::exists(exe)) exe.clear();
            item.insert(QStringLiteral("executable"), exe);
            QString cover;
            const QDir install(item.value(QStringLiteral("installDir")).toString());
            const QStringList covers = install.entryList({QStringLiteral("*cover*.jpg"), QStringLiteral("*cover*.png"),
                                                          QStringLiteral("*library*.jpg")}, QDir::Files);
            if (!covers.isEmpty()) cover = install.filePath(covers.first());
            item.insert(QStringLiteral("coverPath"), cover);
            appendGame(item);
        }
    }
    const QStringList epicLaunchers = {
        QStringLiteral("C:/Program Files/Epic Games/Launcher/Portal/Binaries/Win64/EpicGamesLauncher.exe"),
        QStringLiteral("C:/Program Files (x86)/Epic Games/Launcher/Portal/Binaries/Win32/EpicGamesLauncher.exe")
    };
    for (const QString &path : epicLaunchers)
        if (QFileInfo::exists(path)) { m_epicLauncher = path; break; }

    const QString riotJsonPath = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
        + QStringLiteral("/Riot Games/RiotClientInstalls.json");
    const QString riotJson = readTextFile(riotJsonPath);
    if (!riotJson.isEmpty()) {
        const QJsonObject riotRoot = QJsonDocument::fromJson(riotJson.toUtf8()).object();
        m_riotClient = QDir::fromNativeSeparators(riotRoot.value(QStringLiteral("rc_live")).toString(
            riotRoot.value(QStringLiteral("rc_default")).toString()));
        const auto riotGames = vytrix::games::parseRiotInstalls(riotJson.toStdString());
        const QJsonObject associated = riotRoot.value(QStringLiteral("associated_client")).toObject();
        for (const auto &parsed : riotGames) {
            QVariantMap item;
            item.insert(QStringLiteral("id"), QString::fromStdString(parsed.id));
            item.insert(QStringLiteral("name"), QString::fromStdString(parsed.name));
            item.insert(QStringLiteral("launcher"), QStringLiteral("riot"));
            item.insert(QStringLiteral("launchId"), QString::fromStdString(parsed.launchId));
            QString install;
            for (auto it = associated.begin(); it != associated.end(); ++it) {
                if (it.key().contains(QString::fromStdString(parsed.name), Qt::CaseInsensitive) ||
                    it.key().contains(QString::fromStdString(parsed.launchId), Qt::CaseInsensitive)) {
                    install = QDir::fromNativeSeparators(it.key());
                    if (m_riotClient.isEmpty())
                        m_riotClient = QDir::fromNativeSeparators(it.value().toString());
                    break;
                }
            }
            item.insert(QStringLiteral("installDir"), install);
            QString exe;
            if (parsed.launchId == "valorant")
                exe = findExecutableNamed(install, {QStringLiteral("VALORANT-Win64-Shipping.exe"), QStringLiteral("VALORANT.exe")});
            else
                exe = findExecutableNamed(install, {QStringLiteral("League of Legends.exe")});
            item.insert(QStringLiteral("executable"), exe);
            QString cover;
            const QDir coverDir(install);
            const QStringList covers = coverDir.entryList({QStringLiteral("*cover*.jpg"), QStringLiteral("*splash*.jpg"),
                                                           QStringLiteral("*.png")}, QDir::Files);
            if (!covers.isEmpty()) cover = coverDir.filePath(covers.first());
            item.insert(QStringLiteral("coverPath"), cover);
            appendGame(item);
        }
    }

    m_discoveredGames = discovered;
    m_lastLibraryScanMs = QDateTime::currentMSecsSinceEpoch();
}

const GameAgentManager::ProcessInfo *GameAgentManager::runningProcessFor(const QString &gameId) const
{
    for (const ProcessInfo &process : m_runningProcesses)
        if (process.gameId == gameId) return &process;
    return nullptr;
}

bool GameAgentManager::gameIsListed(const QString &gameId) const
{
    for (const QVariant &value : games())
        if (value.toMap().value(QStringLiteral("id")).toString() == gameId) return true;
    return false;
}

QVariantMap GameAgentManager::discoveredGameMap(const QVariantMap &game, const ProcessInfo *process) const
{
    const QString id = game.value(QStringLiteral("id")).toString();
    const QString exe = game.value(QStringLiteral("executable")).toString();
    QVariantMap item = gameMap(id, game.value(QStringLiteral("name")).toString(),
                               QFileInfo(exe).fileName(), process ? process->imagePath : exe, false, process);
    item.insert(QStringLiteral("custom"), false);
    item.insert(QStringLiteral("launcher"), game.value(QStringLiteral("launcher")));
    item.insert(QStringLiteral("launcherLabel"), launcherLabel(game.value(QStringLiteral("launcher")).toString()));
    item.insert(QStringLiteral("launchId"), game.value(QStringLiteral("launchId")));
    item.insert(QStringLiteral("installDir"), game.value(QStringLiteral("installDir")));
    const QString cover = game.value(QStringLiteral("coverPath")).toString();
    item.insert(QStringLiteral("coverPath"), cover);
    item.insert(QStringLiteral("coverUrl"), cover.isEmpty() ? QString() : QUrl::fromLocalFile(cover).toString());
    const bool canLaunch = (!exe.isEmpty() && QFileInfo::exists(exe))
        || (game.value(QStringLiteral("launcher")).toString() == QLatin1String("steam") && !m_steamExe.isEmpty())
        || (game.value(QStringLiteral("launcher")).toString() == QLatin1String("epic") && !m_epicLauncher.isEmpty())
        || (game.value(QStringLiteral("launcher")).toString() == QLatin1String("riot") && !m_riotClient.isEmpty());
    item.insert(QStringLiteral("launchable"), canLaunch);
    return item;
}

QVariantList GameAgentManager::games() const
{
    QVariantList result;
    QSet<QString> listedNames;
    QSet<QString> listedExes;

    for (const QVariant &value : m_discoveredGames) {
        const QVariantMap game = value.toMap();
        const QString id = game.value(QStringLiteral("id")).toString();
        const ProcessInfo *found = runningProcessFor(id);
        if (!found) {
            const QString exeName = QFileInfo(game.value(QStringLiteral("executable")).toString()).fileName();
            for (const ProcessInfo &process : m_runningProcesses) {
                if (!exeName.isEmpty() && process.imageName.compare(exeName, Qt::CaseInsensitive) == 0) {
                    found = &process;
                    break;
                }
                if (process.gameName.compare(game.value(QStringLiteral("name")).toString(), Qt::CaseInsensitive) == 0) {
                    found = &process;
                    break;
                }
            }
        }
        result << discoveredGameMap(game, found);
        listedNames.insert(game.value(QStringLiteral("name")).toString().toCaseFolded());
        const QString exe = game.value(QStringLiteral("executable")).toString();
        if (!exe.isEmpty()) listedExes.insert(normalizedPath(exe));
    }

    for (const QJsonValue &value : m_customGames) {
        const QJsonObject game = value.toObject();
        const QString id = game.value(QStringLiteral("id")).toString();
        const QString path = game.value(QStringLiteral("exePath")).toString();
        if (listedExes.contains(normalizedPath(path))) continue;
        const ProcessInfo *found = runningProcessFor(id);
        QVariantMap item = gameMap(id, game.value(QStringLiteral("name")).toString(), QFileInfo(path).fileName(),
                                   found ? found->imagePath : path, false, found);
        item.insert(QStringLiteral("launcher"), QStringLiteral("manual"));
        item.insert(QStringLiteral("launcherLabel"), QStringLiteral("Adicionado"));
        item.insert(QStringLiteral("coverPath"), QString());
        item.insert(QStringLiteral("coverUrl"), QString());
        result << item;
        listedNames.insert(game.value(QStringLiteral("name")).toString().toCaseFolded());
    }

    for (const auto &known : vx::gaming::kKnownGames) {
        const QString id = gameIdForKnown(known);
        const ProcessInfo *found = runningProcessFor(id);
        if (!found) continue;
        if (listedNames.contains(gameTitleForKnown(known).toCaseFolded())) continue;
        QVariantMap item = gameMap(id, gameTitleForKnown(known), found->imageName, found->imagePath, true, found);
        item.insert(QStringLiteral("launcher"), QStringLiteral("catalog"));
        item.insert(QStringLiteral("launcherLabel"), QStringLiteral("Em execução"));
        item.insert(QStringLiteral("coverUrl"), QString());
        item.insert(QStringLiteral("launchable"), false);
        result << item;
    }
    return result;
}

QVariantList GameAgentManager::runningGames() const
{
    QVariantList result;
    for (const ProcessInfo &process : m_runningProcesses) {
        const bool builtin = process.gameId.startsWith(QStringLiteral("builtin:"));
        result << gameMap(process.gameId, process.gameName, process.imageName, process.imagePath,
                          builtin, &process);
    }
    return result;
}

int GameAgentManager::runningCount() const
{
    QSet<QString> activeIds;
    for (const ProcessInfo &process : m_runningProcesses)
        activeIds.insert(process.gameId);
    return static_cast<int>(activeIds.size());
}

QVector<GameAgentManager::ProcessInfo> GameAgentManager::enumerateRunningGames() const
{
    QVector<ProcessInfo> result;
#ifdef _WIN32
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) return result;

    QHash<QString, QVector<QJsonObject>> customGamesByExecutable;
    for (const QJsonValue &value : m_customGames) {
        const QJsonObject game = value.toObject();
        const QString key = QFileInfo(game.value(QStringLiteral("exePath")).toString()).fileName().toCaseFolded();
        if (!key.isEmpty()) customGamesByExecutable[key].append(game);
    }

    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    if (Process32FirstW(snapshot, &entry)) {
        do {
            const QString imageName = QString::fromWCharArray(entry.szExeFile);
            const QString imageKey = imageName.toCaseFolded();
            const auto *known = vx::gaming::findKnownGameByProcess(imageName.toStdString());
            const bool possibleCustom = customGamesByExecutable.contains(imageKey);
            bool possibleDiscovered = false;
            for (const QVariant &value : m_discoveredGames) {
                const QString exeName = QFileInfo(value.toMap().value(QStringLiteral("executable")).toString()).fileName();
                if (!exeName.isEmpty() && exeName.compare(imageName, Qt::CaseInsensitive) == 0) {
                    possibleDiscovered = true;
                    break;
                }
            }
            // Avoid opening/querying every Windows process every 1.8 seconds. Only inspect
            // processes whose executable name is in the built-in, custom or discovered catalogue.
            if (!known && !possibleCustom && !possibleDiscovered) continue;

            const ProcessQuery query = queryProcess(entry.th32ProcessID, PROCESS_QUERY_LIMITED_INFORMATION);
            const QString imagePath = query.imagePath;
            QString gameId;
            QString gameName;

            // Custom entries require an exact executable path match; a reused file name
            // from another directory must never inherit the user's profile.
            if (!imagePath.isEmpty()) {
                const QString normalized = normalizedPath(imagePath);
                const QVector<QJsonObject> candidates = customGamesByExecutable.value(imageKey);
                for (const QJsonObject &game : candidates) {
                    const QString configuredPath = game.value(QStringLiteral("exePath")).toString();
                    if (normalizedPath(configuredPath) == normalized) {
                        gameId = game.value(QStringLiteral("id")).toString();
                        gameName = game.value(QStringLiteral("name")).toString();
                        break;
                    }
                }
            }

            if (gameId.isEmpty()) {
                for (const QVariant &value : m_discoveredGames) {
                    const QVariantMap game = value.toMap();
                    const QString exe = game.value(QStringLiteral("executable")).toString();
                    if (!exe.isEmpty() && !imagePath.isEmpty() &&
                        normalizedPath(exe) == normalizedPath(imagePath)) {
                        gameId = game.value(QStringLiteral("id")).toString();
                        gameName = game.value(QStringLiteral("name")).toString();
                        break;
                    }
                    if (gameId.isEmpty() && QFileInfo(exe).fileName().compare(imageName, Qt::CaseInsensitive) == 0) {
                        gameId = game.value(QStringLiteral("id")).toString();
                        gameName = game.value(QStringLiteral("name")).toString();
                    }
                }
            }

            if (gameId.isEmpty() && known) {
                gameId = gameIdForKnown(*known);
                gameName = gameTitleForKnown(*known);
            }

            if (!gameId.isEmpty()) {
                ProcessInfo process;
                process.gameId = gameId;
                process.gameName = gameName;
                process.imageName = imageName;
                process.imagePath = imagePath;
                process.processId = entry.th32ProcessID;
                process.creationTime = query.creationTime;
                process.priorityClass = query.priorityClass;
                if (query.error != ERROR_SUCCESS || process.imagePath.isEmpty() || process.priorityClass == 0)
                    process.note = QStringLiteral("Detectado pelo nome; o Windows não permitiu consultar todos os dados do processo.");
                result << process;
            }
        } while (Process32NextW(snapshot, &entry));
    }
    CloseHandle(snapshot);
#endif
    return result;
}

void GameAgentManager::removeStaleSessions(const QVector<ProcessInfo> &processes)
{
    bool changed = false;
    for (qsizetype i = m_activeSessions.size(); i-- > 0;) {
        const ActiveSession &session = m_activeSessions.at(i);
        bool found = false;
        for (const ProcessInfo &process : processes) {
            if (process.gameId == session.gameId &&
                vx::gaming::sameProcessIdentity(session.processId, session.creationTime,
                                                 process.processId, process.creationTime) &&
                normalizedPath(process.imagePath) == normalizedPath(session.imagePath)) {
                found = true;
                break;
            }
        }
        if (!found) {
            // If the process still exists but was not in the game catalogue anymore,
            // restore only when PID + creation time + path still match.
            const bool restored = restoreRuntimePriority(session);
            if (restored) {
                m_activeSessions.removeAt(i);
                changed = true;
            } else {
                setStatus(QStringLiteral("Não foi possível verificar/restaurar a prioridade de uma sessão anterior. O registo foi mantido."));
            }
        }
    }
    if (changed) saveState();
}

bool GameAgentManager::applyRuntimePriority(const ProcessInfo &process)
{
    if (priorityForGame(process.gameId) != QLatin1String("above_normal")) return true;
#ifdef _WIN32
    if (process.processId == 0 || process.creationTime == 0 || process.imagePath.isEmpty() ||
        process.priorityClass == 0) {
        setStatus(QStringLiteral("O jogo foi detectado, mas o Windows não permitiu consultar a identidade completa para aplicar o perfil."));
        return false;
    }
    for (const ActiveSession &session : m_activeSessions) {
        if (session.gameId == process.gameId &&
            vx::gaming::sameProcessIdentity(session.processId, session.creationTime,
                                             process.processId, process.creationTime) &&
            normalizedPath(session.imagePath) == normalizedPath(process.imagePath))
            return true;
    }

    ActiveSession session;
    session.gameId = process.gameId;
    session.imagePath = process.imagePath;
    session.processId = process.processId;
    session.creationTime = process.creationTime;
    session.originalPriority = process.priorityClass;
    m_activeSessions << session;
    QString stateError;
    if (!saveState(&stateError)) {
        m_activeSessions.removeLast();
        setStatus(QStringLiteral("Não foi possível guardar o snapshot da prioridade: %1").arg(stateError));
        return false;
    }

    HANDLE handle = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_SET_INFORMATION,
                                FALSE, process.processId);
    if (!handle) {
        m_activeSessions.removeLast();
        saveState();
        setStatus(QStringLiteral("O jogo foi detectado, mas o Windows recusou o acesso necessário à prioridade: %1")
                  .arg(win32Error(GetLastError())));
        return false;
    }
    FILETIME creation{}, exit{}, kernel{}, user{};
    std::vector<wchar_t> path(32768, L'\0');
    DWORD size = static_cast<DWORD>(path.size());
    const bool identityOk = GetProcessTimes(handle, &creation, &exit, &kernel, &user) &&
        fileTimeValue(creation) == process.creationTime &&
        QueryFullProcessImageNameW(handle, 0, path.data(), &size) &&
        normalizedPath(QString::fromWCharArray(path.data(), static_cast<qsizetype>(size))) == normalizedPath(process.imagePath);
    bool applied = false;
    if (identityOk && SetPriorityClass(handle, ABOVE_NORMAL_PRIORITY_CLASS))
        applied = GetPriorityClass(handle) == ABOVE_NORMAL_PRIORITY_CLASS;
    const DWORD error = GetLastError();
    CloseHandle(handle);
    if (!applied) {
        restoreRuntimePriority(session);
        m_activeSessions.removeLast();
        saveState();
        setStatus(identityOk
            ? QStringLiteral("O Windows não confirmou a prioridade Acima do normal: %1").arg(win32Error(error))
            : QStringLiteral("A identidade do processo mudou antes de aplicar a prioridade; não foi feita qualquer alteração."));
        return false;
    }
    return true;
#else
    Q_UNUSED(process)
    return false;
#endif
}

bool GameAgentManager::restoreRuntimePriority(const ActiveSession &session) const
{
#ifdef _WIN32
    HANDLE handle = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_SET_INFORMATION,
                                FALSE, session.processId);
    if (!handle) {
        const DWORD error = GetLastError();
        // A ausência do processo significa que a prioridade temporária já deixou de existir.
        return error == ERROR_INVALID_PARAMETER || error == ERROR_NOT_FOUND;
    }
    FILETIME creation{}, exit{}, kernel{}, user{};
    std::vector<wchar_t> path(32768, L'\0');
    DWORD size = static_cast<DWORD>(path.size());
    const bool identityOk = GetProcessTimes(handle, &creation, &exit, &kernel, &user) &&
        fileTimeValue(creation) == session.creationTime &&
        QueryFullProcessImageNameW(handle, 0, path.data(), &size) &&
        normalizedPath(QString::fromWCharArray(path.data(), static_cast<qsizetype>(size))) == normalizedPath(session.imagePath);
    if (!identityOk) {
        CloseHandle(handle);
        return true; // PID reciclado ou executável diferente: nunca tocar no processo novo.
    }
    const BOOL restored = SetPriorityClass(handle, session.originalPriority);
    const bool verified = restored && GetPriorityClass(handle) == session.originalPriority;
    CloseHandle(handle);
    return verified;
#else
    Q_UNUSED(session)
    return true;
#endif
}

void GameAgentManager::restoreAllRuntimePriorities()
{
    bool changed = false;
    for (qsizetype i = m_activeSessions.size(); i-- > 0;) {
        if (restoreRuntimePriority(m_activeSessions.at(i))) {
            m_activeSessions.removeAt(i);
            changed = true;
        }
    }
    if (changed) saveState();
}

void GameAgentManager::reconcileSessions(const QVector<ProcessInfo> &processes)
{
    removeStaleSessions(processes);
    if (!m_stateReady) return;
    if (!m_autoApply) {
        restoreAllRuntimePriorities();
        return;
    }

    for (const ProcessInfo &process : processes) {
        if (priorityForGame(process.gameId) == QLatin1String("above_normal"))
            applyRuntimePriority(process);
    }
}

void GameAgentManager::managePowerPlan(int activeGames)
{
    if (!m_systemOperations || !m_stateReady) return;
    const bool wantPlan = m_useGamePowerPlan && activeGames > 0;
    if (wantPlan && !m_ownedPowerPlan) {
        // Never take ownership of a plan/snapshot created manually by the user.
        if (m_systemOperations->powerRestoreAvailable()) {
            if (!m_systemOperations->gamePlanActive())
                setStatus(QStringLiteral("O plano de energia tem um restauro manual pendente; o Game Agent não o vai substituir."));
            return;
        }
        if (m_systemOperations->activateGamePlan() && m_systemOperations->gamePlanActive()) {
            m_ownedPowerPlan = true;
            if (!saveState()) {
                // The SystemOperations journal remains the fallback recovery record.
                m_systemOperations->restorePowerPlan();
                m_ownedPowerPlan = false;
                setStatus(QStringLiteral("O plano foi revertido porque não foi possível guardar a propriedade do Game Agent."));
            } else {
                setStatus(QStringLiteral("Jogo detectado: plano VYTRIX Jogo activado temporariamente."));
            }
        }
        return;
    }

    if (!wantPlan && m_ownedPowerPlan) {
        if (m_systemOperations->gamePlanActive()) {
            if (m_systemOperations->restorePowerPlan()) {
                m_ownedPowerPlan = false;
                saveState();
                setStatus(QStringLiteral("Sessão de jogo terminada: plano de energia original restaurado."));
            }
        } else {
            // The user changed the plan while playing. Do not overwrite that choice.
            m_ownedPowerPlan = false;
            saveState();
            setStatus(QStringLiteral("O plano de energia foi alterado externamente; o Game Agent não o vai substituir."));
        }
    }
}

void GameAgentManager::rescanLibrary()
{
    scanInstalledLibraries();
    refresh();
}

void GameAgentManager::refresh()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (m_lastLibraryScanMs == 0 || now - m_lastLibraryScanMs > 30000)
        scanInstalledLibraries();
    const QVector<ProcessInfo> processes = enumerateRunningGames();
    m_runningProcesses = processes;
    reconcileSessions(processes);
    managePowerPlan(runningCount());

    if (processes.isEmpty()) {
        if (m_status.isEmpty() || m_status.startsWith(QStringLiteral("Jogo detectado")) ||
            m_status.startsWith(QStringLiteral("Sessão de jogo")))
            m_status = QStringLiteral("À procura de jogos conhecidos e adicionados manualmente.");
    } else {
        QStringList names;
        for (const ProcessInfo &process : processes)
            if (!names.contains(process.gameName)) names << process.gameName;
        if (!names.isEmpty() && !m_status.contains(QStringLiteral("não foi possível")))
            m_status = QStringLiteral("Jogo(s) detectado(s): %1").arg(names.join(QStringLiteral(", ")));
    }
    emit stateChanged();
}

bool GameAgentManager::addGameFromDialog()
{
    if (!m_stateReady) {
        finish(false, QStringLiteral("Game Agent bloqueado"), m_stateError);
        return false;
    }
    const QString start = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    const QString path = QFileDialog::getOpenFileName(nullptr, QStringLiteral("Adicionar jogo ao VYTRIX"),
                                                       start, QStringLiteral("Executáveis (*.exe)"));
    if (path.isEmpty()) return false;
    const QFileInfo info(path);
    if (!info.exists() || !info.isFile() || info.suffix().compare(QStringLiteral("exe"), Qt::CaseInsensitive) != 0) {
        finish(false, QStringLiteral("Executável inválido"), QStringLiteral("Selecciona um ficheiro EXE existente."));
        return false;
    }
    const QString absolute = info.absoluteFilePath();
    const QString normalized = normalizedPath(absolute);
    for (const QJsonValue &value : m_customGames) {
        if (normalizedPath(value.toObject().value(QStringLiteral("exePath")).toString()) == normalized) {
            finish(false, QStringLiteral("Jogo já adicionado"), QStringLiteral("Este executável já existe na Biblioteca."));
            return false;
        }
    }

    QJsonObject game;
    game.insert(QStringLiteral("id"), QStringLiteral("custom-") + QUuid::createUuid().toString(QUuid::WithoutBraces));
    game.insert(QStringLiteral("name"), info.completeBaseName().left(80));
    game.insert(QStringLiteral("exePath"), absolute);
    game.insert(QStringLiteral("gpuPreferenceEnabled"), false);
    game.insert(QStringLiteral("gpuSnapshotValid"), false);
    game.insert(QStringLiteral("gpuPendingRestore"), false);
    m_customGames.append(game);
    if (!saveState()) {
        m_customGames.removeLast();
        finish(false, QStringLiteral("Não foi possível adicionar o jogo"), QStringLiteral("O estado do Game Agent não pôde ser guardado."));
        return false;
    }
    finish(true, QStringLiteral("Jogo adicionado"), QStringLiteral("%1 foi adicionado à Biblioteca. A detecção usa o caminho exacto do executável.").arg(game.value(QStringLiteral("name")).toString()));
    refresh();
    return true;
}

bool GameAgentManager::removeGame(const QString &gameId)
{
    if (!m_stateReady) return false;
    const int index = customGameIndex(gameId);
    if (index < 0) {
        finish(false, QStringLiteral("Biblioteca"), QStringLiteral("Só é possível remover jogos adicionados manualmente."));
        return false;
    }
    for (const ProcessInfo &process : m_runningProcesses) {
        if (process.gameId == gameId) {
            finish(false, QStringLiteral("Jogo em execução"), QStringLiteral("Fecha o jogo antes de o remover da Biblioteca."));
            return false;
        }
    }

    QJsonObject game = m_customGames.at(index).toObject();
    if (game.value(QStringLiteral("gpuSnapshotValid")).toBool()) {
        // Persist a restore journal before touching the Windows graphics setting.
        QJsonObject journal = game;
        journal.insert(QStringLiteral("gpuPendingRestore"), true);
        const QJsonObject durableRestoreJournal = journal;
        m_customGames[index] = journal;
        if (!saveState()) {
            m_customGames[index] = game;
            finish(false, QStringLiteral("Não foi possível preparar o restauro"),
                   QStringLiteral("O snapshot não pôde ser guardado; a preferência gráfica não foi alterada."));
            return false;
        }

        QString restoreError;
        if (!restoreGpuPreference(journal, &restoreError)) {
            m_customGames[index] = journal;
            finish(false, QStringLiteral("Restauro gráfico falhou"),
                   QStringLiteral("O jogo foi mantido na Biblioteca e o restauro ficou pendente: %1").arg(restoreError));
            return false;
        }

        journal.insert(QStringLiteral("gpuPreferenceEnabled"), false);
        journal.insert(QStringLiteral("gpuPendingRestore"), false);
        journal.insert(QStringLiteral("gpuSnapshotValid"), false);
        journal.remove(QStringLiteral("gpuOriginalExists"));
        journal.remove(QStringLiteral("gpuOriginalType"));
        journal.remove(QStringLiteral("gpuOriginalData"));
        m_customGames[index] = journal;
        if (!saveState()) {
            // The on-disk journal still contains the original value and can safely retry
            // the idempotent restore on the next launch.
            m_customGames[index] = durableRestoreJournal;
            finish(false, QStringLiteral("Restauro concluído, estado pendente"),
                   QStringLiteral("A preferência foi reposta, mas o estado final não pôde ser guardado. O jogo foi mantido para recuperação na próxima abertura."));
            return false;
        }
        game = journal;
    }

    const bool hadProfile = m_gameProfiles.contains(gameId);
    const QJsonObject previousProfile = m_gameProfiles.value(gameId).toObject();
    m_customGames.removeAt(index);
    m_gameProfiles.remove(gameId);
    if (!saveState()) {
        m_customGames.insert(index, game);
        if (hadProfile) m_gameProfiles.insert(gameId, previousProfile);
        finish(false, QStringLiteral("Não foi possível remover"),
               QStringLiteral("O jogo permanece na Biblioteca. A preferência gráfica original já foi restaurada."));
        return false;
    }
    finish(true, QStringLiteral("Jogo removido"),
           QStringLiteral("O jogo foi removido e a preferência gráfica original foi reposta, quando existia."));
    refresh();
    return true;
}

void GameAgentManager::hideLauncherWindows() const
{
#ifdef _WIN32
    struct Context {
        static BOOL CALLBACK callback(HWND hwnd, LPARAM)
        {
            if (!IsWindowVisible(hwnd)) return TRUE;
            DWORD pid = 0;
            GetWindowThreadProcessId(hwnd, &pid);
            if (!pid) return TRUE;
            HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
            if (!process) return TRUE;
            wchar_t path[MAX_PATH]{};
            DWORD size = MAX_PATH;
            const BOOL ok = QueryFullProcessImageNameW(process, 0, path, &size);
            CloseHandle(process);
            if (!ok) return TRUE;
            const QString name = QFileInfo(QString::fromWCharArray(path)).fileName().toCaseFolded();
            if (name == QLatin1String("steam.exe") || name == QLatin1String("epicgameslauncher.exe") ||
                name == QLatin1String("riotclientux.exe") || name == QLatin1String("riotclientservices.exe"))
                ShowWindow(hwnd, SW_SHOWMINNOACTIVE);
            return TRUE;
        }
    };
    EnumWindows(&Context::callback, 0);
#endif
}

bool GameAgentManager::launchGame(const QString &gameId)
{
    if (!m_stateReady) return false;

    vytrix::games::DiscoveredGame parsed;
    QString customPath;
    const int customIndex = customGameIndex(gameId);
    if (customIndex >= 0) {
        customPath = m_customGames.at(customIndex).toObject().value(QStringLiteral("exePath")).toString();
        parsed.id = gameId.toStdString();
        parsed.launcher = "manual";
        parsed.executable = customPath.toStdString();
        parsed.name = m_customGames.at(customIndex).toObject().value(QStringLiteral("name")).toString().toStdString();
    } else {
        bool found = false;
        for (const QVariant &value : m_discoveredGames) {
            const QVariantMap game = value.toMap();
            if (game.value(QStringLiteral("id")).toString() != gameId) continue;
            parsed.id = gameId.toStdString();
            parsed.name = game.value(QStringLiteral("name")).toString().toStdString();
            parsed.launcher = game.value(QStringLiteral("launcher")).toString().toStdString();
            parsed.executable = game.value(QStringLiteral("executable")).toString().toStdString();
            parsed.launchId = game.value(QStringLiteral("launchId")).toString().toStdString();
            parsed.installDir = game.value(QStringLiteral("installDir")).toString().toStdString();
            found = true;
            break;
        }
        if (!found) {
            finish(false, QStringLiteral("Entrar no jogo"), QStringLiteral("Este jogo não está na biblioteca instalada."));
            return false;
        }
    }

    if (!parsed.executable.empty() && !QFileInfo::exists(QString::fromStdString(parsed.executable)))
        parsed.executable.clear();

    const auto plan = vytrix::games::buildBackgroundLaunch(
        parsed, m_steamExe.toStdString(), m_epicLauncher.toStdString(), m_riotClient.toStdString());
    if (!plan.valid) {
        finish(false, QStringLiteral("Não foi possível iniciar o jogo"),
               QStringLiteral("Não há um executável seguro nem um launcher disponível para este jogo."));
        return false;
    }

    QStringList args;
    for (const auto &arg : plan.arguments) args << QString::fromStdString(arg);
    const QString program = QString::fromStdString(plan.program);
    const QString workDir = plan.workingDir.empty() ? QFileInfo(program).absolutePath()
                                                    : QString::fromStdString(plan.workingDir);
    if (!QProcess::startDetached(program, args, workDir)) {
        finish(false, QStringLiteral("Não foi possível iniciar o jogo"),
               QStringLiteral("O Windows recusou iniciar o jogo. Alguns títulos pedem o launcher oficial."));
        return false;
    }
    if (plan.hideLauncher) {
        hideLauncherWindows();
        QTimer::singleShot(700, this, [this]() { hideLauncherWindows(); });
        QTimer::singleShot(1800, this, [this]() { hideLauncherWindows(); });
    }
    finish(true, QStringLiteral("Jogo iniciado"),
           QStringLiteral("O jogo foi iniciado. O launcher permanece em segundo plano."));
    return true;
}

bool GameAgentManager::setGamePriority(const QString &gameId, const QString &priority)
{
    if (!m_stateReady || !vx::gaming::isAllowedPriority(priority.toStdString())) {
        finish(false, QStringLiteral("Perfil inválido"), QStringLiteral("Só são permitidas as prioridades Normal e Acima do normal."));
        return false;
    }
    if (!gameIsListed(gameId) && customGameIndex(gameId) < 0) return false;

    // Restore the previous runtime value before changing the profile for a live process.
    for (qsizetype i = m_activeSessions.size(); i-- > 0;) {
        if (m_activeSessions.at(i).gameId == gameId) {
            if (!restoreRuntimePriority(m_activeSessions.at(i))) {
                finish(false, QStringLiteral("Prioridade não alterada"),
                       QStringLiteral("Não foi possível repor a prioridade anterior; o snapshot foi mantido."));
                return false;
            }
            m_activeSessions.removeAt(i);
        }
    }

    const bool hadProfile = m_gameProfiles.contains(gameId);
    const QJsonObject previousProfile = m_gameProfiles.value(gameId).toObject();
    QJsonObject profile = previousProfile;
    profile.insert(QStringLiteral("priority"), priority);
    m_gameProfiles.insert(gameId, profile);
    if (!saveState()) {
        if (hadProfile) m_gameProfiles.insert(gameId, previousProfile);
        else m_gameProfiles.remove(gameId);
        // A refresh can safely re-apply the previous profile if automatic mode is enabled.
        refresh();
        finish(false, QStringLiteral("Perfil não guardado"), QStringLiteral("Não foi possível guardar a prioridade do jogo; a configuração anterior foi mantida."));
        return false;
    }
    finish(true, QStringLiteral("Perfil actualizado"), QStringLiteral("Prioridade definida como %1. Só será aplicada quando o Game Agent estiver activo.").arg(priorityLabel(priority)));
    refresh();
    return true;
}

bool GameAgentManager::writeGpuPreference(QJsonObject &game, bool enabled, QString *error)
{
#ifdef _WIN32
    const QString path = game.value(QStringLiteral("exePath")).toString();
    const QFileInfo executableInfo(path);
    if (!vx::gaming::isValidExecutablePath(path.toStdString()) ||
        !executableInfo.exists() || !executableInfo.isFile()) {
        if (error) *error = QStringLiteral("O executável já não existe ou o caminho não é válido. Volta a seleccioná-lo na Biblioteca.");
        return false;
    }
    if (enabled) {
        if (game.value(QStringLiteral("gpuPreferenceEnabled")).toBool()) return true;
        bool originalExists = false;
        DWORD originalType = REG_NONE;
        QByteArray originalData;
        if (!readGpuRegistryValue(path, &originalExists, &originalType, &originalData, error)) return false;
        game.insert(QStringLiteral("gpuSnapshotValid"), true);
        game.insert(QStringLiteral("gpuPendingRestore"), true);
        game.insert(QStringLiteral("gpuOriginalExists"), originalExists);
        game.insert(QStringLiteral("gpuOriginalType"), static_cast<int>(originalType));
        game.insert(QStringLiteral("gpuOriginalData"), QString::fromLatin1(originalData.toBase64()));

        const int index = customGameIndex(game.value(QStringLiteral("id")).toString());
        if (index < 0) {
            if (error) *error = QStringLiteral("O executável não pertence à Biblioteca personalizada.");
            return false;
        }
        const QJsonObject previous = m_customGames.at(index).toObject();
        m_customGames[index] = game;
        if (!saveState()) {
            m_customGames[index] = previous;
            if (error) *error = QStringLiteral("Não foi possível guardar o snapshot original da preferência gráfica.");
            return false;
        }

        QStringList preservedTokens;
        if (originalExists) {
            if ((originalType != REG_SZ && originalType != REG_EXPAND_SZ) ||
                (originalData.size() % static_cast<qsizetype>(sizeof(wchar_t))) != 0) {
                if (error) *error = QStringLiteral("O valor de preferência gráfica não está num formato textual suportado; por segurança, não foi alterado.");
                // Remove the provisional snapshot because no registry write was attempted.
                game.insert(QStringLiteral("gpuSnapshotValid"), false);
                game.insert(QStringLiteral("gpuPendingRestore"), false);
                game.remove(QStringLiteral("gpuOriginalExists"));
                game.remove(QStringLiteral("gpuOriginalType"));
                game.remove(QStringLiteral("gpuOriginalData"));
                m_customGames[index] = game;
                saveState();
                return false;
            }
            const QString originalText = QString::fromWCharArray(
                reinterpret_cast<const wchar_t *>(originalData.constData()),
                static_cast<qsizetype>(originalData.size() / sizeof(wchar_t))).trimmed();
            const QStringList tokens = originalText.split(QLatin1Char(';'), Qt::SkipEmptyParts);
            for (const QString &token : tokens) {
                const QString trimmed = token.trimmed();
                if (!trimmed.startsWith(QStringLiteral("GpuPreference="), Qt::CaseInsensitive) &&
                    !trimmed.isEmpty())
                    preservedTokens << trimmed;
            }
        }
        preservedTokens << QStringLiteral("GpuPreference=2");
        const std::wstring value = (preservedTokens.join(QLatin1Char(';')) + QLatin1Char(';')).toStdWString();
        const QByteArray bytes(reinterpret_cast<const char *>(value.c_str()),
                               static_cast<qsizetype>((value.size() + 1) * sizeof(wchar_t)));
        const DWORD writeType = originalExists ? originalType : REG_SZ;
        if (!writeGpuRegistryValue(path, writeType, bytes, error)) {
            QJsonObject rollback = game;
            QString rollbackError;
            if (restoreGpuPreference(rollback, &rollbackError)) {
                rollback.insert(QStringLiteral("gpuSnapshotValid"), false);
                rollback.insert(QStringLiteral("gpuPendingRestore"), false);
                rollback.insert(QStringLiteral("gpuPreferenceEnabled"), false);
                rollback.remove(QStringLiteral("gpuOriginalExists"));
                rollback.remove(QStringLiteral("gpuOriginalType"));
                rollback.remove(QStringLiteral("gpuOriginalData"));
                m_customGames[index] = rollback;
                saveState();
            } else if (error) {
                *error += QStringLiteral(" A reposição imediata também falhou: %1. O snapshot foi mantido para recuperação.").arg(rollbackError);
            }
            return false;
        }

        bool exists = false;
        DWORD type = REG_NONE;
        QByteArray verified;
        QString verifyError;
        const DWORD expectedType = originalExists ? originalType : REG_SZ;
        if (!readGpuRegistryValue(path, &exists, &type, &verified, &verifyError) || !exists || type != expectedType) {
            QJsonObject rollback = game;
            QString rollbackError;
            const bool restored = restoreGpuPreference(rollback, &rollbackError);
            if (restored) {
                rollback.insert(QStringLiteral("gpuSnapshotValid"), false);
                rollback.insert(QStringLiteral("gpuPendingRestore"), false);
                rollback.insert(QStringLiteral("gpuPreferenceEnabled"), false);
                rollback.remove(QStringLiteral("gpuOriginalExists"));
                rollback.remove(QStringLiteral("gpuOriginalType"));
                rollback.remove(QStringLiteral("gpuOriginalData"));
                m_customGames[index] = rollback;
                saveState();
            }
            if (error) *error = QStringLiteral("O Windows não devolveu a preferência gráfica esperada. %1").arg(verifyError);
            if (!restored && error) *error += QStringLiteral(" Restauro pendente: %1").arg(rollbackError);
            return false;
        }
        const QString verifiedText = QString::fromWCharArray(
            reinterpret_cast<const wchar_t *>(verified.constData()),
            static_cast<qsizetype>(verified.size() / sizeof(wchar_t)));
        const QStringList verifiedTokens = verifiedText.split(QLatin1Char(';'), Qt::SkipEmptyParts);
        bool hasHighPerformanceToken = false;
        for (const QString &token : verifiedTokens) {
            if (token.trimmed().compare(QStringLiteral("GpuPreference=2"), Qt::CaseInsensitive) == 0) {
                hasHighPerformanceToken = true;
                break;
            }
        }
        if (!hasHighPerformanceToken) {
            QJsonObject rollback = game;
            QString rollbackError;
            const bool restored = restoreGpuPreference(rollback, &rollbackError);
            if (restored) {
                rollback.insert(QStringLiteral("gpuSnapshotValid"), false);
                rollback.insert(QStringLiteral("gpuPendingRestore"), false);
                rollback.insert(QStringLiteral("gpuPreferenceEnabled"), false);
                rollback.remove(QStringLiteral("gpuOriginalExists"));
                rollback.remove(QStringLiteral("gpuOriginalType"));
                rollback.remove(QStringLiteral("gpuOriginalData"));
                m_customGames[index] = rollback;
                saveState();
            }
            if (error) *error = QStringLiteral("O Windows não confirmou o token GpuPreference=2.");
            if (!restored && error) *error += QStringLiteral(" Restauro pendente: %1").arg(rollbackError);
            return false;
        }
        game.insert(QStringLiteral("gpuPreferenceEnabled"), true);
        game.insert(QStringLiteral("gpuPendingRestore"), false);
        m_customGames[index] = game;
        if (!saveState()) {
            QJsonObject rollback = game;
            QString rollbackError;
            if (restoreGpuPreference(rollback, &rollbackError)) {
                rollback.insert(QStringLiteral("gpuSnapshotValid"), false);
                rollback.insert(QStringLiteral("gpuPendingRestore"), false);
                rollback.insert(QStringLiteral("gpuPreferenceEnabled"), false);
                rollback.remove(QStringLiteral("gpuOriginalExists"));
                rollback.remove(QStringLiteral("gpuOriginalType"));
                rollback.remove(QStringLiteral("gpuOriginalData"));
                m_customGames[index] = rollback;
                saveState();
            } else {
                rollback.insert(QStringLiteral("gpuPendingRestore"), true);
                m_customGames[index] = rollback;
                saveState(); // best effort: the earlier durable journal remains the fallback
                if (error)
                    *error = QStringLiteral("A preferência foi escrita, mas o estado final não pôde ser guardado. A recuperação está pendente: %1").arg(rollbackError);
            }
            if (error && error->isEmpty()) *error = QStringLiteral("Não foi possível guardar o estado final da preferência gráfica; foi tentado o restauro.");
            return false;
        }
        return true;
    }

    if (!game.value(QStringLiteral("gpuSnapshotValid")).toBool()) {
        if (error) *error = QStringLiteral("Não existe snapshot da preferência gráfica para restaurar.");
        return false;
    }
    if (!restoreGpuPreference(game, error)) return false;
    game.insert(QStringLiteral("gpuPreferenceEnabled"), false);
    game.insert(QStringLiteral("gpuSnapshotValid"), false);
    game.insert(QStringLiteral("gpuPendingRestore"), false);
    game.remove(QStringLiteral("gpuOriginalExists"));
    game.remove(QStringLiteral("gpuOriginalType"));
    game.remove(QStringLiteral("gpuOriginalData"));
    return true;
#else
    Q_UNUSED(game)
    Q_UNUSED(enabled)
    if (error) *error = QStringLiteral("A preferência gráfica por aplicação só está disponível no Windows.");
    return false;
#endif
}

bool GameAgentManager::restoreGpuPreference(QJsonObject &game, QString *error)
{
#ifdef _WIN32
    const QString path = game.value(QStringLiteral("exePath")).toString();
    if (!game.value(QStringLiteral("gpuSnapshotValid")).toBool()) {
        if (error) *error = QStringLiteral("Não existe snapshot gráfico válido.");
        return false;
    }
    const bool originalExists = game.value(QStringLiteral("gpuOriginalExists")).toBool(false);
    if (originalExists) {
        const DWORD type = static_cast<DWORD>(game.value(QStringLiteral("gpuOriginalType")).toInt(REG_NONE));
        const QByteArray data = QByteArray::fromBase64(game.value(QStringLiteral("gpuOriginalData")).toString().toLatin1());
        if (!writeGpuRegistryValue(path, type, data, error)) return false;
        bool exists = false;
        DWORD verifiedType = REG_NONE;
        QByteArray verified;
        if (!readGpuRegistryValue(path, &exists, &verifiedType, &verified, error) || !exists ||
            verifiedType != type || verified != data) {
            if (error && error->isEmpty()) *error = QStringLiteral("O Windows não confirmou o valor original da preferência gráfica.");
            return false;
        }
    } else {
        if (!deleteGpuRegistryValue(path, error)) return false;
        bool exists = false;
        DWORD type = REG_NONE;
        QByteArray data;
        if (!readGpuRegistryValue(path, &exists, &type, &data, error) || exists) {
            if (error && error->isEmpty()) *error = QStringLiteral("O valor gráfico continuou presente após o pedido de remoção.");
            return false;
        }
    }
    return true;
#else
    Q_UNUSED(game)
    if (error) *error = QStringLiteral("Operação disponível apenas no Windows.");
    return false;
#endif
}

bool GameAgentManager::setGameGpuPreference(const QString &gameId, bool enabled)
{
    if (!m_stateReady) return false;
    const int index = customGameIndex(gameId);
    if (index < 0) {
        finish(false, QStringLiteral("Preferência gráfica"), QStringLiteral("Adiciona o executável do jogo à Biblioteca para configurar a preferência por aplicação."));
        return false;
    }

    QJsonObject game = m_customGames.at(index).toObject();
    if (enabled) {
        if (game.value(QStringLiteral("gpuPreferenceEnabled")).toBool()) return true;
        QString error;
        if (!writeGpuPreference(game, true, &error)) {
            finish(false, QStringLiteral("Preferência gráfica"), error);
            return false;
        }
        // writeGpuPreference persists the snapshot before the registry write and the
        // confirmed final state afterwards.
    } else {
        if (!game.value(QStringLiteral("gpuSnapshotValid")).toBool()) {
            finish(false, QStringLiteral("Preferência gráfica"), QStringLiteral("Não existe snapshot para restaurar."));
            return false;
        }
        QJsonObject journal = game;
        journal.insert(QStringLiteral("gpuPendingRestore"), true);
        m_customGames[index] = journal;
        if (!saveState()) {
            m_customGames[index] = game;
            finish(false, QStringLiteral("Restauro não iniciado"),
                   QStringLiteral("Não foi possível guardar o snapshot de recuperação; a preferência gráfica não foi alterada."));
            return false;
        }

        game = journal;
        QString error;
        if (!writeGpuPreference(game, false, &error)) {
            m_customGames[index] = journal;
            finish(false, QStringLiteral("Preferência gráfica"),
                   QStringLiteral("O restauro ficou pendente e será tentado novamente na próxima abertura: %1").arg(error));
            return false;
        }
        m_customGames[index] = game;
        if (!saveState()) {
            // Keep the durable pending-restore journal in memory and on disk for recovery.
            m_customGames[index] = journal;
            finish(false, QStringLiteral("Restauro concluído, estado pendente"),
                   QStringLiteral("A preferência foi reposta, mas não foi possível guardar a confirmação. O Game Agent repetirá o restauro na próxima abertura."));
            return false;
        }
    }

    finish(true, enabled ? QStringLiteral("GPU preferida definida") : QStringLiteral("Preferência gráfica restaurada"),
           enabled ? QStringLiteral("O Windows vai preferir a GPU de alto desempenho na próxima vez que este jogo arrancar.")
                   : QStringLiteral("A preferência gráfica original foi restaurada."));
    emit stateChanged();
    return true;
}

void GameAgentManager::setAutoApply(bool enabled)
{
    if (!m_stateReady || m_autoApply == enabled) return;
    m_autoApply = enabled;
    if (!enabled) restoreAllRuntimePriorities();
    if (!saveState()) {
        m_autoApply = !enabled;
        setStatus(QStringLiteral("Não foi possível guardar a definição do Game Agent."));
    } else {
        setStatus(enabled ? QStringLiteral("Game Agent automático activado. Só aplica prioridades configuradas como Acima do normal.")
                          : QStringLiteral("Game Agent automático desactivado; prioridades temporárias repostas quando possível."));
    }
    refresh();
}

void GameAgentManager::setUseGamePowerPlan(bool enabled)
{
    if (!m_stateReady || m_useGamePowerPlan == enabled) return;
    const bool previous = m_useGamePowerPlan;
    m_useGamePowerPlan = enabled;
    if (!saveState()) {
        m_useGamePowerPlan = previous;
        setStatus(QStringLiteral("Não foi possível guardar a definição do plano de energia automático."));
        emit stateChanged();
        return;
    }
    if (!enabled) managePowerPlan(0);
    else managePowerPlan(runningCount());
    emit stateChanged();
}

void GameAgentManager::setStatus(const QString &status)
{
    if (m_status == status) return;
    m_status = status;
    emit stateChanged();
}

void GameAgentManager::finish(bool success, const QString &title, const QString &message)
{
    setStatus(message);
    emit operationFinished(success, title, message);
}

bool GameAgentManager::saveAndNotify(const QString &title, const QString &message)
{
    QString error;
    if (!saveState(&error)) {
        finish(false, title, QStringLiteral("Não foi possível guardar o estado: %1").arg(error));
        return false;
    }
    finish(true, title, message);
    return true;
}


bool GameAgentManager::restoreAllManagedChanges(QString *error)
{
    if (!m_stateReady) { if (error) *error = m_stateError; return false; }
    m_autoApply = false;
    m_useGamePowerPlan = false;
    if (!saveState(error)) return false;
    restoreAllRuntimePriorities();
    if (!m_activeSessions.isEmpty()) {
        if (error) *error = QStringLiteral("Não foi possível restaurar todas as prioridades temporárias dos jogos que continuam activos.");
        return false;
    }
    if (m_ownedPowerPlan && m_systemOperations) {
        if (!m_systemOperations->restorePowerPlan()) {
            if (error) *error = QStringLiteral("Não foi possível restaurar o plano de energia original do Game Agent.");
            return false;
        }
        m_ownedPowerPlan = false;
    }
#ifdef _WIN32
    for (qsizetype i = 0; i < m_customGames.size(); ++i) {
        QJsonObject game = m_customGames.at(i).toObject();
        if (!game.value(QStringLiteral("gpuSnapshotValid")).toBool() &&
            !game.value(QStringLiteral("gpuPendingRestore")).toBool()) continue;
        QString restoreError;
        if (!restoreGpuPreference(game, &restoreError)) {
            game.insert(QStringLiteral("gpuPendingRestore"), true);
            m_customGames[i] = game;
            saveState();
            if (error) *error = QStringLiteral("Preferência gráfica de %1: %2").arg(game.value(QStringLiteral("name")).toString(), restoreError);
            return false;
        }
        game.insert(QStringLiteral("gpuPreferenceEnabled"), false);
        game.insert(QStringLiteral("gpuSnapshotValid"), false);
        game.insert(QStringLiteral("gpuPendingRestore"), false);
        game.remove(QStringLiteral("gpuOriginalExists"));
        game.remove(QStringLiteral("gpuOriginalType"));
        game.remove(QStringLiteral("gpuOriginalData"));
        m_customGames[i] = game;
    }
#endif
    if (!saveState(error)) return false;
    setStatus(QStringLiteral("Preferências temporárias e estados geridos pelo Game Agent foram restaurados."));
    return true;
}
