#include "StartupManager.h"

#include "MaintenancePolicy.h"

#include <QByteArray>
#include <QCryptographicHash>
#include <QDateTime>
#include <QFile>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QStandardPaths>
#include <QVariantMap>
#include <QUuid>
#include <QSet>
#include <array>
#include <iterator>
#include <string>

#include <algorithm>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winreg.h>
#endif

namespace {
using namespace vytrix::maintenance;

bool isReparsePoint(const QString &path)
{
#ifdef _WIN32
    const DWORD attributes = GetFileAttributesW(reinterpret_cast<LPCWSTR>(path.utf16()));
    return attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
#else
    return QFileInfo(path).isSymLink();
#endif
}


struct RegistrySource {
    const char *id;
    HKEY hive;
    const wchar_t *path;
    REGSAM view;
    bool editable;
    const char *label;
};

#ifdef _WIN32
const std::array<RegistrySource, 8> kRegistrySources{{
    {"user_run_64", HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", KEY_WOW64_64KEY, true, "Utilizador · Run (64-bit)"},
    {"user_run_32", HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", KEY_WOW64_32KEY, true, "Utilizador · Run (32-bit)"},
    {"user_runonce_64", HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\RunOnce", KEY_WOW64_64KEY, false, "Utilizador · RunOnce (64-bit)"},
    {"user_runonce_32", HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\RunOnce", KEY_WOW64_32KEY, false, "Utilizador · RunOnce (32-bit)"},
    {"machine_run_64", HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", KEY_WOW64_64KEY, false, "Sistema · Run (64-bit)"},
    {"machine_run_32", HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", KEY_WOW64_32KEY, false, "Sistema · Run (32-bit)"},
    {"machine_runonce_64", HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\Windows\\CurrentVersion\\RunOnce", KEY_WOW64_64KEY, false, "Sistema · RunOnce (64-bit)"},
    {"machine_runonce_32", HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\Windows\\CurrentVersion\\RunOnce", KEY_WOW64_32KEY, false, "Sistema · RunOnce (32-bit)"}
}};

const RegistrySource *sourceForId(const QString &id)
{
    for (const auto &source : kRegistrySources)
        if (id == QString::fromLatin1(source.id)) return &source;
    return nullptr;
}

QString userStartupFolder()
{
    return QDir(qEnvironmentVariable("APPDATA")).filePath(
        QStringLiteral("Microsoft/Windows/Start Menu/Programs/Startup"));
}

QString commonStartupFolder()
{
    return QDir(qEnvironmentVariable("PROGRAMDATA")).filePath(
        QStringLiteral("Microsoft/Windows/Start Menu/Programs/Startup"));
}

QString disabledStartupFolder()
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation))
        .filePath(QStringLiteral("DisabledStartup"));
}

QString encodeName(const QString &name)
{
    return QString::fromLatin1(name.toUtf8().toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
}

QString decodeName(const QString &name)
{
    return QString::fromUtf8(QByteArray::fromBase64(name.toLatin1(), QByteArray::Base64UrlEncoding));
}

bool safeFileName(const QString &name)
{
    return !name.isEmpty() && name != QLatin1String(".") && name != QLatin1String("..") &&
           QFileInfo(name).fileName() == name && !name.contains(QLatin1Char('/')) &&
           !name.contains(QLatin1Char('\\')) &&
           (name.endsWith(QStringLiteral(".lnk"), Qt::CaseInsensitive) ||
            name.endsWith(QStringLiteral(".url"), Qt::CaseInsensitive));
}

bool pathWithin(const QString &root, const QString &candidate)
{
    const QString normalizedRoot = QDir::cleanPath(QFileInfo(root).absoluteFilePath());
    const QString normalizedCandidate = QDir::cleanPath(QFileInfo(candidate).absoluteFilePath());
    const QString prefix = normalizedRoot.endsWith(QDir::separator()) ? normalizedRoot : normalizedRoot + QDir::separator();
    return normalizedCandidate.startsWith(prefix, Qt::CaseInsensitive);
}

bool registryReadValue(const RegistrySource &source, const QString &name,
                       DWORD &type, QByteArray &data, bool &exists, QString *error)
{
    exists = false;
    HKEY key = nullptr;
    const LONG opened = RegOpenKeyExW(source.hive, source.path, 0, KEY_QUERY_VALUE | source.view, &key);
    if (opened == ERROR_FILE_NOT_FOUND) return true;
    if (opened != ERROR_SUCCESS) {
        if (error) *error = QStringLiteral("Não foi possível ler a origem do arranque (erro %1).").arg(opened);
        return false;
    }
    const std::wstring valueName = name.toStdWString();
    DWORD bytes = 0;
    LONG result = RegQueryValueExW(key, valueName.c_str(), nullptr, &type, nullptr, &bytes);
    if (result == ERROR_FILE_NOT_FOUND) { RegCloseKey(key); return true; }
    if (result != ERROR_SUCCESS || bytes > 16384) {
        RegCloseKey(key);
        if (error) *error = QStringLiteral("O valor de arranque é demasiado grande ou não pôde ser lido.");
        return false;
    }
    data.resize(static_cast<qsizetype>(bytes));
    result = RegQueryValueExW(key, valueName.c_str(), nullptr, &type,
        reinterpret_cast<LPBYTE>(data.data()), &bytes);
    RegCloseKey(key);
    if (result != ERROR_SUCCESS) {
        if (error) *error = QStringLiteral("Não foi possível ler os dados do valor de arranque (erro %1).").arg(result);
        return false;
    }
    data.resize(static_cast<qsizetype>(bytes));
    exists = true;
    return true;
}

QString registryCommand(DWORD type, const QByteArray &data)
{
    if (type == REG_SZ || type == REG_EXPAND_SZ) {
        QString value = QString::fromWCharArray(reinterpret_cast<const wchar_t *>(data.constData()),
                                                data.size() / static_cast<qsizetype>(sizeof(wchar_t)));
        while (value.endsWith(QChar::Null)) value.chop(1);
        return value;
    }
    return QStringLiteral("Dados de registo (%1 bytes)").arg(data.size());
}

QVariantMap registryEntry(const QString &sourceId, const QString &name, DWORD type,
                          const QByteArray &data, bool enabled, bool editable, const QString &sourceLabel)
{
    QVariantMap entry;
    entry.insert(QStringLiteral("id"), QStringLiteral("reg:%1:%2").arg(sourceId, encodeName(name)));
    entry.insert(QStringLiteral("name"), name.isEmpty() ? QStringLiteral("(sem nome)") : name);
    entry.insert(QStringLiteral("command"), registryCommand(type, data));
    entry.insert(QStringLiteral("source"), sourceLabel);
    entry.insert(QStringLiteral("scope"), sourceId.startsWith(QLatin1String("machine"))
        ? QStringLiteral("Computador") : QStringLiteral("Utilizador"));
    entry.insert(QStringLiteral("enabled"), enabled);
    entry.insert(QStringLiteral("editable"), editable);
    entry.insert(QStringLiteral("kind"), QStringLiteral("registry"));
    entry.insert(QStringLiteral("impact"), QStringLiteral("Não medido pelo Windows"));
    return entry;
}

bool registryWriteValue(const RegistrySource &source, const QString &name,
                        DWORD type, const QByteArray &data, QString *error)
{
    HKEY key = nullptr;
    DWORD disposition = 0;
    const LONG opened = RegCreateKeyExW(source.hive, source.path, 0, nullptr, 0,
        KEY_SET_VALUE | KEY_QUERY_VALUE | source.view, nullptr, &key, &disposition);
    Q_UNUSED(disposition)
    if (opened != ERROR_SUCCESS) {
        if (error) *error = QStringLiteral("Não foi possível abrir a origem de arranque para restauro (erro %1).").arg(opened);
        return false;
    }
    const std::wstring valueName = name.toStdWString();
    const LONG result = RegSetValueExW(key, valueName.c_str(), 0, type,
        reinterpret_cast<const BYTE *>(data.constData()), static_cast<DWORD>(data.size()));
    RegCloseKey(key);
    if (result != ERROR_SUCCESS) {
        if (error) *error = QStringLiteral("Não foi possível restaurar o valor de arranque (erro %1).").arg(result);
        return false;
    }
    DWORD verifiedType = 0;
    QByteArray verified;
    bool exists = false;
    if (!registryReadValue(source, name, verifiedType, verified, exists, error) || !exists ||
        verifiedType != type || verified != data) {
        if (error && error->isEmpty()) *error = QStringLiteral("O Windows não confirmou o valor original do arranque.");
        return false;
    }
    return true;
}

QByteArray sha256File(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    QCryptographicHash hash(QCryptographicHash::Sha256);
    while (!file.atEnd()) {
        const QByteArray chunk = file.read(1024 * 1024);
        if (chunk.isEmpty() && file.error() != QFileDevice::NoError) return {};
        hash.addData(chunk);
    }
    return hash.result();
}

bool moveFileSafe(const QString &from, const QString &to)
{
    if (QFileInfo(from).isSymLink() || QFileInfo(to).exists()) return false;
#ifdef _WIN32
    return MoveFileExW(reinterpret_cast<LPCWSTR>(from.utf16()), reinterpret_cast<LPCWSTR>(to.utf16()),
                       MOVEFILE_WRITE_THROUGH) == TRUE;
#else
    return QFile::rename(from, to);
#endif
}

#endif // _WIN32

} // namespace

StartupManager::StartupManager(const QString &stateFile, QObject *parent)
    : QObject(parent), m_stateFile(stateFile)
{
    m_stateReady = loadState();
    if (!m_stateReady) setStatus(QStringLiteral("O estado de arranque está inválido; as alterações estão bloqueadas."));
    refresh();
}

bool StartupManager::validateState(const QJsonObject &state, QString *error) const
{
    if (state.value(QStringLiteral("schema")).toInt(-1) != 1) {
        if (error) *error = QStringLiteral("Versão de estado de arranque desconhecida.");
        return false;
    }
    const QJsonObject disabled = state.value(QStringLiteral("disabled")).toObject();
    if (disabled.size() > 256) {
        if (error) *error = QStringLiteral("Existem demasiadas entradas de arranque guardadas.");
        return false;
    }
    for (auto it = disabled.constBegin(); it != disabled.constEnd(); ++it) {
        if (!it.value().isObject()) { if (error) *error = QStringLiteral("Snapshot de arranque inválido."); return false; }
        const QJsonObject snapshot = it.value().toObject();
        const QString kind = snapshot.value(QStringLiteral("kind")).toString();
        if (kind == QLatin1String("registry")) {
            const QString source = snapshot.value(QStringLiteral("source")).toString();
            const QString name = snapshot.value(QStringLiteral("name")).toString();
            const QByteArray data = QByteArray::fromBase64(snapshot.value(QStringLiteral("data")).toString().toLatin1());
            const int type = snapshot.value(QStringLiteral("type")).toInt(-1);
            const QByteArray sourceBytes = source.toLatin1();
            if (!isMutableStartupSource(std::string_view(sourceBytes.constData(), static_cast<std::size_t>(sourceBytes.size()))) ||
                name.isEmpty() || name.size() > 512 || data.size() > 16384 || type < 0 || type > 11 ||
                !it.key().startsWith(QStringLiteral("reg:%1:").arg(source))) {
                if (error) *error = QStringLiteral("Snapshot de registo fora da lista permitida.");
                return false;
            }
        } else if (kind == QLatin1String("folder")) {
            const QString fileName = snapshot.value(QStringLiteral("fileName")).toString();
            const QString storedName = snapshot.value(QStringLiteral("storedName")).toString();
            const QByteArray signature = QByteArray::fromHex(snapshot.value(QStringLiteral("sha256")).toString().toLatin1());
            const qint64 size = snapshot.value(QStringLiteral("size")).toVariant().toLongLong();
            if (!safeFileName(fileName) || !safeFileName(storedName) ||
                !storedName.startsWith(QStringLiteral("vytrix-")) || signature.size() != 32 || size < 0 ||
                !it.key().startsWith(QStringLiteral("folder:user:"))) {
                if (error) *error = QStringLiteral("Snapshot da pasta de arranque inválido.");
                return false;
            }
        } else {
            if (error) *error = QStringLiteral("Tipo de snapshot de arranque desconhecido.");
            return false;
        }
    }
    return true;
}

bool StartupManager::loadState()
{
    m_state = QJsonObject{{QStringLiteral("schema"), 1}, {QStringLiteral("disabled"), QJsonObject{}}};
    QFile file(m_stateFile);
    if (!file.exists()) return true;
    if (!file.open(QIODevice::ReadOnly)) { m_stateError = file.errorString(); return false; }
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject() ||
        !validateState(document.object(), &m_stateError)) {
        if (m_stateError.isEmpty()) m_stateError = parseError.errorString();
        return false;
    }
    m_state = document.object();
    return true;
}

bool StartupManager::saveState(QString *error) const
{
    const QFileInfo info(m_stateFile);
    if (!QDir().mkpath(info.absolutePath())) { if (error) *error = QStringLiteral("Não foi possível criar a pasta do estado de arranque."); return false; }
    QSaveFile file(m_stateFile);
    if (!file.open(QIODevice::WriteOnly)) { if (error) *error = file.errorString(); return false; }
    const QByteArray data = QJsonDocument(m_state).toJson(QJsonDocument::Indented);
    if (file.write(data) != data.size()) { if (error) *error = file.errorString(); file.cancelWriting(); return false; }
    if (!file.commit()) { if (error) *error = file.errorString(); return false; }
    return true;
}

void StartupManager::setStatus(const QString &status)
{
    if (m_status == status) return;
    m_status = status;
    emit statusChanged();
}

void StartupManager::finish(bool success, const QString &title, const QString &message)
{
    setStatus(message);
    emit operationFinished(success, title, message);
}

void StartupManager::refresh()
{
    m_entries.clear();
    m_records.clear();
    m_editableCount = 0;
#ifdef _WIN32
    const QJsonObject disabled = m_state.value(QStringLiteral("disabled")).toObject();
    QSet<QString> seen;

    for (const RegistrySource &source : kRegistrySources) {
        HKEY key = nullptr;
        if (RegOpenKeyExW(source.hive, source.path, 0, KEY_QUERY_VALUE | source.view, &key) != ERROR_SUCCESS)
            continue;
        for (DWORD index = 0; index < 2048; ++index) {
            wchar_t nameBuffer[512]{};
            DWORD nameLength = static_cast<DWORD>(std::size(nameBuffer));
            DWORD type = 0;
            BYTE dataBuffer[16384]{};
            DWORD dataLength = sizeof(dataBuffer);
            const LONG result = RegEnumValueW(key, index, nameBuffer, &nameLength, nullptr, &type,
                                              dataBuffer, &dataLength);
            if (result == ERROR_NO_MORE_ITEMS) break;
            if (result != ERROR_SUCCESS || nameLength == 0 || dataLength > sizeof(dataBuffer)) continue;
            const QString name = QString::fromWCharArray(nameBuffer, static_cast<qsizetype>(nameLength));
            const QString sourceId = QString::fromLatin1(source.id);
            const QString id = QStringLiteral("reg:%1:%2").arg(sourceId, encodeName(name));
            if (disabled.contains(id) || seen.contains(id)) continue;
            const QByteArray data(reinterpret_cast<const char *>(dataBuffer), static_cast<qsizetype>(dataLength));
            QVariantMap entry = registryEntry(sourceId, name, type, data, true, source.editable,
                QString::fromLatin1(source.label));
            m_records.insert(id, entry);
            m_entries.push_back(entry);
            seen.insert(id);
            if (source.editable) ++m_editableCount;
        }
        RegCloseKey(key);
    }

    const auto enumerateFolder = [this, &seen](const QString &root, bool editable, const QString &source,
                                               const QString &scope) {
        const QDir directory(root);
        if (!directory.exists() || QFileInfo(root).isSymLink()) return;
        const QFileInfoList files = directory.entryInfoList({QStringLiteral("*.lnk"), QStringLiteral("*.url")},
            QDir::Files | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System | QDir::NoSymLinks,
            QDir::Name | QDir::IgnoreCase);
        for (const QFileInfo &info : files) {
            if (info.isSymLink() || isReparsePoint(info.absoluteFilePath())) continue;
            const QString fileName = info.fileName();
            const QString id = QStringLiteral("folder:%1:%2").arg(source, encodeName(fileName));
            if (seen.contains(id) || m_state.value(QStringLiteral("disabled")).toObject().contains(id)) continue;
            QVariantMap entry;
            entry.insert(QStringLiteral("id"), id);
            entry.insert(QStringLiteral("name"), fileName);
            entry.insert(QStringLiteral("command"), QStringLiteral("Atalho de arranque"));
            entry.insert(QStringLiteral("source"), source == QLatin1String("user_startup_folder")
                ? QStringLiteral("Pasta Startup do utilizador") : QStringLiteral("Pasta Startup comum"));
            entry.insert(QStringLiteral("scope"), scope);
            entry.insert(QStringLiteral("enabled"), true);
            entry.insert(QStringLiteral("editable"), editable);
            entry.insert(QStringLiteral("kind"), QStringLiteral("folder"));
            entry.insert(QStringLiteral("impact"), QStringLiteral("Não medido pelo Windows"));
            m_records.insert(id, entry);
            m_entries.push_back(entry);
            seen.insert(id);
            if (editable) ++m_editableCount;
        }
    };
    enumerateFolder(userStartupFolder(), true, QStringLiteral("user_startup_folder"), QStringLiteral("Utilizador"));
    enumerateFolder(commonStartupFolder(), false, QStringLiteral("common_startup_folder"), QStringLiteral("Computador"));

    for (auto it = disabled.constBegin(); it != disabled.constEnd(); ++it) {
        const QJsonObject snapshot = it.value().toObject();
        QVariantMap entry;
        if (snapshot.value(QStringLiteral("kind")).toString() == QLatin1String("registry")) {
            const QString sourceId = snapshot.value(QStringLiteral("source")).toString();
            const RegistrySource *source = sourceForId(sourceId);
            if (!source) continue;
            const QString name = snapshot.value(QStringLiteral("name")).toString();
            const DWORD type = static_cast<DWORD>(snapshot.value(QStringLiteral("type")).toInt());
            const QByteArray data = QByteArray::fromBase64(snapshot.value(QStringLiteral("data")).toString().toLatin1());
            entry = registryEntry(sourceId, name, type, data, false, true, QString::fromLatin1(source->label));
        } else {
            const QString name = snapshot.value(QStringLiteral("fileName")).toString();
            entry.insert(QStringLiteral("id"), it.key());
            entry.insert(QStringLiteral("name"), name);
            entry.insert(QStringLiteral("command"), QStringLiteral("Atalho guardado na pasta VYTRIX DisabledStartup"));
            entry.insert(QStringLiteral("source"), QStringLiteral("Pasta Startup do utilizador"));
            entry.insert(QStringLiteral("scope"), QStringLiteral("Utilizador"));
            entry.insert(QStringLiteral("enabled"), false);
            entry.insert(QStringLiteral("editable"), true);
            entry.insert(QStringLiteral("kind"), QStringLiteral("folder"));
            entry.insert(QStringLiteral("impact"), QStringLiteral("Não medido pelo Windows"));
        }
        entry.insert(QStringLiteral("id"), it.key());
        entry.insert(QStringLiteral("enabled"), false);
        entry.insert(QStringLiteral("editable"), true);
        m_records.insert(it.key(), entry);
        m_entries.push_back(entry);
        ++m_editableCount;
    }

    std::sort(m_entries.begin(), m_entries.end(), [](const QVariant &left, const QVariant &right) {
        const QVariantMap a = left.toMap(), b = right.toMap();
        return a.value(QStringLiteral("name")).toString().compare(b.value(QStringLiteral("name")).toString(), Qt::CaseInsensitive) < 0;
    });
    setStatus(QStringLiteral("%1 entrada(s) detectada(s); %2 podem ser geridas pelo VYTRIX. O impacto é informativo e não é medido pelo Windows.")
              .arg(m_entries.size()).arg(m_editableCount));
#else
    setStatus(QStringLiteral("O gestor de arranque só está disponível no Windows."));
#endif
    emit entriesChanged();
}

bool StartupManager::disableRegistryEntry(const QVariantMap &entry, QString *error)
{
#ifdef _WIN32
    const QString id = entry.value(QStringLiteral("id")).toString();
    // Records are built from the fixed registry catalog; derive source from the ID and validate it.
    const QStringList parts = id.split(QLatin1Char(':'));
    if (parts.size() != 3 || parts.at(0) != QLatin1String("reg")) {
        if (error) *error = QStringLiteral("Identificador de arranque inválido.");
        return false;
    }
    const QString sourceName = parts.at(1);
    const RegistrySource *source = sourceForId(sourceName);
    const QByteArray sourceBytes = sourceName.toLatin1();
    if (!source || !isMutableStartupSource(std::string_view(sourceBytes.constData(), static_cast<std::size_t>(sourceBytes.size())))) {
        if (error) *error = QStringLiteral("Só é possível desactivar entradas Run do utilizador.");
        return false;
    }
    const QString name = decodeName(parts.at(2));
    DWORD type = 0;
    QByteArray data;
    bool exists = false;
    if (!registryReadValue(*source, name, type, data, exists, error) || !exists) {
        if (error && error->isEmpty()) *error = QStringLiteral("A entrada já não existe no registo.");
        return false;
    }
    QJsonObject disabled = m_state.value(QStringLiteral("disabled")).toObject();
    if (disabled.contains(id)) { if (error) *error = QStringLiteral("A entrada já está desactivada pelo VYTRIX."); return false; }
    QJsonObject snapshot;
    snapshot.insert(QStringLiteral("kind"), QStringLiteral("registry"));
    snapshot.insert(QStringLiteral("source"), sourceName);
    snapshot.insert(QStringLiteral("name"), name);
    snapshot.insert(QStringLiteral("type"), static_cast<int>(type));
    snapshot.insert(QStringLiteral("data"), QString::fromLatin1(data.toBase64()));
    snapshot.insert(QStringLiteral("capturedAt"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
    disabled.insert(id, snapshot);
    m_state.insert(QStringLiteral("disabled"), disabled);
    if (!saveState(error)) { disabled.remove(id); m_state.insert(QStringLiteral("disabled"), disabled); return false; }

    const auto discardSnapshot = [&]() -> bool {
        QJsonObject current = m_state.value(QStringLiteral("disabled")).toObject();
        current.remove(id);
        m_state.insert(QStringLiteral("disabled"), current);
        QString persistError;
        if (saveState(&persistError)) return true;
        current.insert(id, snapshot);
        m_state.insert(QStringLiteral("disabled"), current);
        if (error) *error = QStringLiteral("A operação não foi concluída e o snapshot continua pendente: %1").arg(persistError);
        return false;
    };

    HKEY key = nullptr;
    const LONG opened = RegOpenKeyExW(source->hive, source->path, 0, KEY_SET_VALUE | KEY_QUERY_VALUE | source->view, &key);
    const LONG removed = opened == ERROR_SUCCESS ? RegDeleteValueW(key, name.toStdWString().c_str()) : opened;
    if (key) RegCloseKey(key);

    DWORD verifyType = 0;
    QByteArray verifyData;
    bool stillExists = false;
    QString verifyError;
    const bool readBack = registryReadValue(*source, name, verifyType, verifyData, stillExists, &verifyError);

    if (!readBack) {
        if (error) *error = QStringLiteral("Não foi possível confirmar o estado da entrada após a operação (erro %1). O snapshot foi mantido: %2")
            .arg(removed).arg(verifyError);
        return false;
    }
    if (!stillExists) {
        // Mesmo que RegDeleteValue tenha devolvido erro, a entrada já não existe;
        // manter o snapshot é necessário para permitir o restauro posterior.
        return true;
    }
    if (verifyType != type || verifyData != data) {
        if (error) *error = QStringLiteral("A entrada foi alterada por outra aplicação durante a operação. O snapshot original foi mantido e não foram sobrescritos os novos dados.");
        return false;
    }
    if (removed == ERROR_SUCCESS) {
        if (error) *error = QStringLiteral("O Windows indicou sucesso, mas a entrada continua presente. A operação foi cancelada sem alterar os dados originais.");
    } else if (error) {
        *error = QStringLiteral("Não foi possível desactivar a entrada (erro %1). A configuração original permanece activa.").arg(removed);
    }
    discardSnapshot();
    return false;
#else
    Q_UNUSED(entry)
    if (error) *error = QStringLiteral("Disponível apenas no Windows.");
    return false;
#endif
}

bool StartupManager::restoreRegistryEntry(const QString &entryId, QString *error)
{
#ifdef _WIN32
    const QJsonObject disabled = m_state.value(QStringLiteral("disabled")).toObject();
    const QJsonObject snapshot = disabled.value(entryId).toObject();
    const QString sourceName = snapshot.value(QStringLiteral("source")).toString();
    const RegistrySource *source = sourceForId(sourceName);
    if (snapshot.value(QStringLiteral("kind")).toString() != QLatin1String("registry") || !source) {
        if (error) *error = QStringLiteral("Snapshot de arranque desconhecido.");
        return false;
    }
    const QString name = snapshot.value(QStringLiteral("name")).toString();
    const DWORD type = static_cast<DWORD>(snapshot.value(QStringLiteral("type")).toInt());
    const QByteArray data = QByteArray::fromBase64(snapshot.value(QStringLiteral("data")).toString().toLatin1());
    DWORD currentType = 0;
    QByteArray currentData;
    bool exists = false;
    if (!registryReadValue(*source, name, currentType, currentData, exists, error)) return false;
    if (exists && (currentType != type || currentData != data)) {
        if (error) *error = QStringLiteral("Já existe uma entrada com este nome e dados diferentes. O snapshot foi mantido para evitar sobrescrever a escolha do utilizador.");
        return false;
    }
    if (!exists && !registryWriteValue(*source, name, type, data, error)) return false;

    QJsonObject updated = m_state.value(QStringLiteral("disabled")).toObject();
    updated.remove(entryId);
    m_state.insert(QStringLiteral("disabled"), updated);
    if (!saveState(error)) {
        updated.insert(entryId, snapshot);
        m_state.insert(QStringLiteral("disabled"), updated);
        return false;
    }
    return true;
#else
    Q_UNUSED(entryId)
    if (error) *error = QStringLiteral("Disponível apenas no Windows.");
    return false;
#endif
}

bool StartupManager::disableStartupFile(const QVariantMap &entry, QString *error)
{
#ifdef _WIN32
    const QString id = entry.value(QStringLiteral("id")).toString();
    const QStringList parts = id.split(QLatin1Char(':'));
    if (parts.size() != 3 || parts.at(0) != QLatin1String("folder") || parts.at(1) != QLatin1String("user")) {
        if (error) *error = QStringLiteral("Só é possível gerir a pasta Startup do utilizador.");
        return false;
    }
    const QString fileName = decodeName(parts.at(2));
    if (!safeFileName(fileName)) { if (error) *error = QStringLiteral("Nome do atalho inválido."); return false; }
    const QString source = QDir(userStartupFolder()).filePath(fileName);
    const QString sourceRoot = userStartupFolder();
    const QFileInfo sourceInfo(source);
    if (!sourceInfo.exists() || sourceInfo.isSymLink() || isReparsePoint(source) || !pathWithin(sourceRoot, source)) {
        if (error) *error = QStringLiteral("O atalho já não existe ou não pertence à pasta Startup pessoal.");
        return false;
    }
    const QString disabledRoot = disabledStartupFolder();
    if (!QDir().mkpath(disabledRoot) || QFileInfo(disabledRoot).isSymLink() || isReparsePoint(disabledRoot)) {
        if (error) *error = QStringLiteral("Não foi possível preparar a pasta protegida de atalhos desactivados.");
        return false;
    }
    const QString storedName = QStringLiteral("vytrix-%1%2")
        .arg(QUuid::createUuid().toString(QUuid::WithoutBraces), sourceInfo.suffix().isEmpty() ? QString() : QStringLiteral(".") + sourceInfo.suffix());
    const QString destination = QDir(disabledRoot).filePath(storedName);
    QJsonObject disabled = m_state.value(QStringLiteral("disabled")).toObject();
    if (disabled.contains(id)) { if (error) *error = QStringLiteral("O atalho já está desactivado pelo VYTRIX."); return false; }
    const QByteArray originalHash = sha256File(source);
    if (originalHash.isEmpty()) {
        if (error) *error = QStringLiteral("Não foi possível calcular a assinatura do atalho antes de o mover.");
        return false;
    }
    QJsonObject snapshot;
    snapshot.insert(QStringLiteral("kind"), QStringLiteral("folder"));
    snapshot.insert(QStringLiteral("fileName"), fileName);
    snapshot.insert(QStringLiteral("storedName"), storedName);
    snapshot.insert(QStringLiteral("sha256"), QString::fromLatin1(originalHash.toHex()));
    snapshot.insert(QStringLiteral("size"), static_cast<qint64>(sourceInfo.size()));
    snapshot.insert(QStringLiteral("capturedAt"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
    disabled.insert(id, snapshot);
    m_state.insert(QStringLiteral("disabled"), disabled);
    if (!saveState(error)) { disabled.remove(id); m_state.insert(QStringLiteral("disabled"), disabled); return false; }
    if (!moveFileSafe(source, destination)) {
        disabled.remove(id);
        m_state.insert(QStringLiteral("disabled"), disabled);
        saveState(nullptr);
        if (error) *error = QStringLiteral("Não foi possível mover o atalho para a pasta de recuperação.");
        return false;
    }
    const QByteArray movedHash = sha256File(destination);
    if (movedHash != originalHash) {
        const bool rolledBack = moveFileSafe(destination, source);
        if (rolledBack) {
            disabled.remove(id);
            m_state.insert(QStringLiteral("disabled"), disabled);
            saveState(nullptr);
        }
        if (error) *error = QStringLiteral("A assinatura do atalho mudou durante a operação.%1")
            .arg(rolledBack ? QStringLiteral(" O ficheiro original foi reposto.")
                            : QStringLiteral(" O snapshot foi mantido na pasta de recuperação."));
        return false;
    }
    return true;
#else
    Q_UNUSED(entry)
    if (error) *error = QStringLiteral("Disponível apenas no Windows.");
    return false;
#endif
}

bool StartupManager::restoreStartupFile(const QString &entryId, QString *error)
{
#ifdef _WIN32
    const QJsonObject disabled = m_state.value(QStringLiteral("disabled")).toObject();
    const QJsonObject snapshot = disabled.value(entryId).toObject();
    const QString fileName = snapshot.value(QStringLiteral("fileName")).toString();
    const QString storedName = snapshot.value(QStringLiteral("storedName")).toString();
    if (snapshot.value(QStringLiteral("kind")).toString() != QLatin1String("folder") ||
        !safeFileName(fileName) || !safeFileName(storedName) || !storedName.startsWith(QStringLiteral("vytrix-"))) {
        if (error) *error = QStringLiteral("Snapshot da pasta Startup inválido.");
        return false;
    }
    const QString source = QDir(disabledStartupFolder()).filePath(storedName);
    const QString destination = QDir(userStartupFolder()).filePath(fileName);
    if (!pathWithin(disabledStartupFolder(), source) || !pathWithin(userStartupFolder(), destination)) {
        if (error) *error = QStringLiteral("O caminho do snapshot está fora das pastas de recuperação autorizadas.");
        return false;
    }
    const QByteArray expectedHash = QByteArray::fromHex(snapshot.value(QStringLiteral("sha256")).toString().toLatin1());
    if (expectedHash.size() != 32) {
        if (error) *error = QStringLiteral("A assinatura SHA-256 do snapshot está inválida.");
        return false;
    }
    if (!QFileInfo(source).exists()) {
        // Idempotência: um crash depois do MoveFileEx mas antes da gravação do ledger
        // não deixa o snapshot preso se o ficheiro já foi reposto e a assinatura coincide.
        if (QFileInfo(destination).exists() && !QFileInfo(destination).isSymLink() &&
            !isReparsePoint(destination) && sha256File(destination) == expectedHash) {
            QJsonObject updated = m_state.value(QStringLiteral("disabled")).toObject();
            updated.remove(entryId);
            m_state.insert(QStringLiteral("disabled"), updated);
            if (!saveState(error)) {
                updated.insert(entryId, snapshot);
                m_state.insert(QStringLiteral("disabled"), updated);
                return false;
            }
            return true;
        }
        if (error) *error = QStringLiteral("O atalho de recuperação não foi encontrado ou não corresponde ao ficheiro original.");
        return false;
    }
    if (QFileInfo(source).isSymLink() || isReparsePoint(source) || sha256File(source) != expectedHash) {
        if (error) *error = QStringLiteral("O ficheiro guardado foi alterado ou é um link. O snapshot foi mantido sem o executar.");
        return false;
    }
    if (QFileInfo(destination).exists()) {
        if (error) *error = QStringLiteral("Já existe um atalho com o mesmo nome na pasta Startup. O original foi mantido em recuperação.");
        return false;
    }
    if (!moveFileSafe(source, destination)) {
        if (error) *error = QStringLiteral("Não foi possível restaurar o atalho para a pasta Startup.");
        return false;
    }
    QJsonObject updated = m_state.value(QStringLiteral("disabled")).toObject();
    updated.remove(entryId);
    m_state.insert(QStringLiteral("disabled"), updated);
    if (!saveState(error)) {
        updated.insert(entryId, snapshot);
        m_state.insert(QStringLiteral("disabled"), updated);
        // The file is already restored; next retry detects the collision only if a different file appeared.
        return false;
    }
    return true;
#else
    Q_UNUSED(entryId)
    if (error) *error = QStringLiteral("Disponível apenas no Windows.");
    return false;
#endif
}

bool StartupManager::setEntryEnabled(const QString &entryId, bool enabled)
{
    if (!m_stateReady) {
        finish(false, QStringLiteral("Gestor de arranque"), QStringLiteral("O estado de recuperação está inválido. Nenhuma alteração foi efectuada."));
        return false;
    }
    const auto record = m_records.constFind(entryId);
    if (record == m_records.constEnd() || !record->value(QStringLiteral("editable")).toBool()) {
        finish(false, QStringLiteral("Gestor de arranque"), QStringLiteral("Esta entrada é apenas de leitura ou já não está disponível."));
        return false;
    }
    const bool currentlyEnabled = record->value(QStringLiteral("enabled")).toBool();
    if (currentlyEnabled == enabled) return true;
    QString error;
    const QString kind = record->value(QStringLiteral("kind")).toString();
    bool success = false;
    if (kind == QLatin1String("registry"))
        success = enabled ? restoreRegistryEntry(entryId, &error) : disableRegistryEntry(record.value(), &error);
    else if (kind == QLatin1String("folder"))
        success = enabled ? restoreStartupFile(entryId, &error) : disableStartupFile(record.value(), &error);
    else error = QStringLiteral("Tipo de entrada desconhecido.");

    if (!success) {
        finish(false, QStringLiteral("Gestor de arranque"), error);
        return false;
    }
    refresh();
    finish(true, QStringLiteral("Gestor de arranque"), enabled
        ? QStringLiteral("A entrada foi restaurada para o arranque do utilizador.")
        : QStringLiteral("A entrada foi desactivada e guardada para restauro."));
    return true;
}

bool StartupManager::restoreAllManagedChanges(QString *error)
{
    if (!m_stateReady) { if (error) *error = m_stateError; return false; }
    const QStringList ids = m_state.value(QStringLiteral("disabled")).toObject().keys();
    bool success = true;
    QStringList failures;
    for (const QString &id : ids) {
        QString localError;
        const QJsonObject snapshot = m_state.value(QStringLiteral("disabled")).toObject().value(id).toObject();
        const bool restored = snapshot.value(QStringLiteral("kind")).toString() == QLatin1String("registry")
            ? restoreRegistryEntry(id, &localError) : restoreStartupFile(id, &localError);
        if (!restored) { success = false; failures << (id + QStringLiteral(": ") + localError); }
    }
    refresh();
    if (!success && error) *error = failures.join(QStringLiteral("\n"));
    if (success) setStatus(QStringLiteral("Todas as entradas geridas pelo VYTRIX foram restauradas."));
    else setStatus(QStringLiteral("Restauro parcial; os snapshots por resolver foram mantidos."));
    return success;
}
