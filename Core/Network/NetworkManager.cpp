#include "NetworkManager.h"

#include "System/Elevation.h"
#include "NetworkPolicy.h"
#include "GameTrafficPolicy.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QUdpSocket>
#include <QAbstractSocket>
#include <QFile>
#include <QHostAddress>
#include <QHostInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRandomGenerator>
#include <QSaveFile>
#include <QSet>
#include <QThread>
#include <QtConcurrent/QtConcurrentRun>
#include <QElapsedTimer>
#include <QVariantMap>
#include <QStringList>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <iphlpapi.h>
#include <netioapi.h>
#include <icmpapi.h>
#include <wbemidl.h>
#include <oleauto.h>
#include <objbase.h>
#include <winreg.h>
#endif

namespace {

QString formatWinError(quint32 code)
{
#ifdef _WIN32
    wchar_t *buffer = nullptr;
    const DWORD chars = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
                                       FORMAT_MESSAGE_IGNORE_INSERTS,
                                       nullptr, static_cast<DWORD>(code), 0,
                                       reinterpret_cast<LPWSTR>(&buffer), 0, nullptr);
    const QString message = chars && buffer
        ? QString::fromWCharArray(buffer, static_cast<qsizetype>(chars)).trimmed()
        : QStringLiteral("Erro do Windows %1").arg(code);
    if (buffer) LocalFree(buffer);
    return message;
#else
    Q_UNUSED(code)
    return QStringLiteral("Funcionalidade disponível apenas no Windows.");
#endif
}

#ifdef _WIN32
QString formatHresult(HRESULT result)
{
    DWORD code = static_cast<DWORD>(result);
    if (HRESULT_FACILITY(result) == FACILITY_WIN32)
        code = HRESULT_CODE(result);
    return formatWinError(code);
}
#endif

QStringList splitAddresses(const QString &value)
{
    QStringList output;
    for (QString item : value.split(QRegularExpression(QStringLiteral("[,\\s]+")), Qt::SkipEmptyParts)) {
        item = item.trimmed();
        if (!item.isEmpty()) output.push_back(item);
    }
    return output;
}

#ifdef _WIN32

int variantIntOr(const QVariant &value, int fallback)
{
    bool ok = false;
    const int parsed = value.toInt(&ok);
    return ok ? parsed : fallback;
}

QString addressToString(const SOCKADDR *address)
{
    if (!address) return {};
    wchar_t buffer[NI_MAXHOST]{};
    const int result = GetNameInfoW(address,
                                   address->sa_family == AF_INET ? sizeof(sockaddr_in) : sizeof(sockaddr_in6),
                                   buffer, static_cast<DWORD>(std::size(buffer)),
                                   nullptr, 0, NI_NUMERICHOST);
    return result == 0 ? QString::fromWCharArray(buffer) : QString();
}

QString guidToString(const GUID &guid)
{
    wchar_t buffer[40]{};
    if (StringFromGUID2(guid, buffer, static_cast<int>(std::size(buffer))) <= 0)
        return {};
    QString value = QString::fromWCharArray(buffer);
    if (value.startsWith(QLatin1Char('{')) && value.endsWith(QLatin1Char('}')))
        value = value.mid(1, value.size() - 2);
    return value.toLower();
}

bool stringToGuid(const QString &text, GUID &guid)
{
    const QByteArray canonical = text.toLatin1();
    if (!vytrix::network::isHexGuid(std::string_view(canonical.constData(),
                                                    static_cast<std::size_t>(canonical.size()))))
        return false;
    const QString withBraces = QStringLiteral("{") + text + QStringLiteral("}");
    return SUCCEEDED(CLSIDFromString(reinterpret_cast<LPOLESTR>(const_cast<ushort *>(withBraces.utf16())), &guid));
}

QString adapterTypeName(ULONG type)
{
    switch (type) {
    case IF_TYPE_ETHERNET_CSMACD: return QStringLiteral("Ethernet");
    case IF_TYPE_IEEE80211: return QStringLiteral("Wi-Fi");
    case IF_TYPE_SOFTWARE_LOOPBACK: return QStringLiteral("Loopback");
    case IF_TYPE_TUNNEL: return QStringLiteral("Túnel / VPN");
    case IF_TYPE_PPP: return QStringLiteral("PPP");
    default: return QStringLiteral("Outro");
    }
}

QString registryAdapterClassKey(const QString &guidText)
{
    const QString rootPath = QStringLiteral("SYSTEM\\CurrentControlSet\\Control\\Class\\{4d36e972-e325-11ce-bfc1-08002be10318}");
    HKEY root = nullptr;
    const std::wstring rootNative = rootPath.toStdWString();
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, rootNative.c_str(), 0, KEY_READ, &root) != ERROR_SUCCESS)
        return {};

    QString found;
    for (DWORD index = 0; ; ++index) {
        wchar_t subkey[256]{};
        DWORD chars = static_cast<DWORD>(std::size(subkey));
        const LONG enumResult = RegEnumKeyExW(root, index, subkey, &chars, nullptr, nullptr, nullptr, nullptr);
        if (enumResult == ERROR_NO_MORE_ITEMS) break;
        if (enumResult != ERROR_SUCCESS) continue;
        HKEY child = nullptr;
        if (RegOpenKeyExW(root, subkey, 0, KEY_READ, &child) != ERROR_SUCCESS) continue;
        wchar_t value[512]{};
        DWORD type = 0;
        DWORD bytes = sizeof(value);
        const LONG query = RegQueryValueExW(child, L"NetCfgInstanceId", nullptr, &type,
                                             reinterpret_cast<BYTE *>(value), &bytes);
        RegCloseKey(child);
        if (query == ERROR_SUCCESS && type == REG_SZ) {
            QString candidate = QString::fromWCharArray(value).trimmed();
            candidate.remove(QLatin1Char('{'));
            candidate.remove(QLatin1Char('}'));
            if (candidate.compare(guidText, Qt::CaseInsensitive) == 0) {
                found = rootPath + QLatin1Char('\\') + QString::fromWCharArray(subkey);
                break;
            }
        }
    }
    RegCloseKey(root);
    return found;
}

bool readRegistryDword(const QString &path, const QString &name, DWORD &value)
{
    HKEY key = nullptr;
    const std::wstring nativePath = path.toStdWString();
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, nativePath.c_str(), 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS)
        return false;
    DWORD type = 0;
    DWORD bytes = sizeof(value);
    const std::wstring nativeName = name.toStdWString();
    const LONG result = RegQueryValueExW(key, nativeName.c_str(), nullptr, &type,
                                         reinterpret_cast<BYTE *>(&value), &bytes);
    RegCloseKey(key);
    return result == ERROR_SUCCESS && type == REG_DWORD && bytes == sizeof(value);
}

struct RegistryValueSnapshot {
    bool exists = false;
    DWORD type = 0;
    QByteArray data;
};

bool readRegistryValue(const QString &path, const QString &name,
                       RegistryValueSnapshot &snapshot, QString &error)
{
    snapshot = {};
    HKEY key = nullptr;
    const std::wstring nativePath = path.toStdWString();
    LONG result = RegOpenKeyExW(HKEY_LOCAL_MACHINE, nativePath.c_str(), 0, KEY_QUERY_VALUE, &key);
    if (result == ERROR_FILE_NOT_FOUND || result == ERROR_PATH_NOT_FOUND)
        return true; // A chave ainda não existe: o estado original é ausência.
    if (result != ERROR_SUCCESS) {
        error = formatWinError(static_cast<DWORD>(result));
        return false;
    }

    const std::wstring nativeName = name.toStdWString();
    DWORD type = 0;
    DWORD bytes = 0;
    result = RegQueryValueExW(key, nativeName.c_str(), nullptr, &type, nullptr, &bytes);
    if (result == ERROR_FILE_NOT_FOUND) {
        RegCloseKey(key);
        return true;
    }
    if (result != ERROR_SUCCESS && result != ERROR_MORE_DATA) {
        error = formatWinError(static_cast<DWORD>(result));
        RegCloseKey(key);
        return false;
    }
    constexpr DWORD kMaxSnapshotBytes = 16 * 1024;
    if (bytes > kMaxSnapshotBytes) {
        error = QStringLiteral("O valor de registo %1 excede o limite seguro do snapshot.").arg(name);
        RegCloseKey(key);
        return false;
    }

    QByteArray data(static_cast<qsizetype>(bytes), Qt::Uninitialized);
    result = RegQueryValueExW(key, nativeName.c_str(), nullptr, &type,
                              reinterpret_cast<BYTE *>(data.data()), &bytes);
    RegCloseKey(key);
    if (result != ERROR_SUCCESS) {
        error = formatWinError(static_cast<DWORD>(result));
        return false;
    }
    data.resize(static_cast<qsizetype>(bytes));
    snapshot.exists = true;
    snapshot.type = type;
    snapshot.data = data;
    return true;
}

bool validAdapterRegistrySnapshot(const QJsonObject &snapshot)
{
    if (!snapshot.value(QStringLiteral("nagle")).isBool() ||
        !snapshot.value(QStringLiteral("nagle")).toBool() ||
        !snapshot.value(QStringLiteral("values")).isObject())
        return false;

    const QJsonObject values = snapshot.value(QStringLiteral("values")).toObject();
    const QStringList expected{QStringLiteral("TcpAckFrequency"), QStringLiteral("TCPNoDelay")};
    if (values.size() != expected.size()) return false;

    for (const QString &name : expected) {
        const QJsonValue value = values.value(name);
        if (!value.isObject()) return false;
        const QJsonObject item = value.toObject();
        if (!item.value(QStringLiteral("exists")).isBool() ||
            !item.value(QStringLiteral("type")).isDouble() ||
            !item.value(QStringLiteral("data")).isString())
            return false;
        const int type = item.value(QStringLiteral("type")).toInt(-1);
        const QByteArray encoded = item.value(QStringLiteral("data")).toString().toLatin1();
        const QByteArray decoded = QByteArray::fromBase64(encoded, QByteArray::AbortOnBase64DecodingErrors);
        if (decoded.size() > 16 * 1024 || decoded.toBase64() != encoded) return false;

        if (!item.value(QStringLiteral("exists")).toBool()) {
            if (type != 0 || !decoded.isEmpty()) return false;
            continue;
        }
        const bool knownType = type == REG_NONE || type == REG_SZ || type == REG_EXPAND_SZ ||
                               type == REG_BINARY || type == REG_DWORD || type == REG_DWORD_BIG_ENDIAN ||
                               type == REG_LINK || type == REG_MULTI_SZ || type == REG_RESOURCE_LIST ||
                               type == REG_FULL_RESOURCE_DESCRIPTOR || type == REG_RESOURCE_REQUIREMENTS_LIST ||
                               type == REG_QWORD;
        if (!knownType) return false;
        if ((type == REG_DWORD || type == REG_DWORD_BIG_ENDIAN) && decoded.size() != sizeof(DWORD)) return false;
        if (type == REG_QWORD && decoded.size() != sizeof(ULONGLONG)) return false;
    }
    return true;
}

bool validTcpSnapshot(const QJsonObject &snapshot)
{
    const QJsonValue value = snapshot.value(QStringLiteral("autotuning"));
    if (!value.isDouble()) return false;
    const double numeric = value.toDouble(-1.0);
    return std::floor(numeric) == numeric && numeric >= 0.0 && numeric <= 4.0;
}

bool writeRegistryDword(const QString &path, const QString &name, DWORD value, QString &error)
{
    HKEY key = nullptr;
    const std::wstring nativePath = path.toStdWString();
    DWORD disposition = 0;
    LONG result = RegCreateKeyExW(HKEY_LOCAL_MACHINE, nativePath.c_str(), 0, nullptr,
                                  REG_OPTION_NON_VOLATILE, KEY_SET_VALUE, nullptr, &key, &disposition);
    if (result != ERROR_SUCCESS) {
        error = formatWinError(static_cast<DWORD>(result));
        return false;
    }
    const std::wstring nativeName = name.toStdWString();
    result = RegSetValueExW(key, nativeName.c_str(), 0, REG_DWORD,
                            reinterpret_cast<const BYTE *>(&value), sizeof(value));
    RegCloseKey(key);
    if (result != ERROR_SUCCESS) {
        error = formatWinError(static_cast<DWORD>(result));
        return false;
    }
    return true;
}

bool restoreRegistryValue(const QString &path, const QString &name,
                          const RegistryValueSnapshot &snapshot, QString &error)
{
    HKEY key = nullptr;
    const std::wstring nativePath = path.toStdWString();
    LONG result = RegOpenKeyExW(HKEY_LOCAL_MACHINE, nativePath.c_str(), 0, KEY_SET_VALUE, &key);
    if (result == ERROR_FILE_NOT_FOUND && !snapshot.exists) return true;
    if (result != ERROR_SUCCESS) {
        error = formatWinError(static_cast<DWORD>(result));
        return false;
    }
    const std::wstring nativeName = name.toStdWString();
    if (!snapshot.exists) {
        result = RegDeleteValueW(key, nativeName.c_str());
        if (result == ERROR_FILE_NOT_FOUND) result = ERROR_SUCCESS;
    } else {
        result = RegSetValueExW(key, nativeName.c_str(), 0, snapshot.type,
                                reinterpret_cast<const BYTE *>(snapshot.data.constData()),
                                static_cast<DWORD>(snapshot.data.size()));
    }
    RegCloseKey(key);
    if (result != ERROR_SUCCESS) {
        error = formatWinError(static_cast<DWORD>(result));
        return false;
    }
    return true;
}

QStringList readAdapterAdvancedProperties(const QString &guid)
{
    QStringList detected;
    const QString keyPath = registryAdapterClassKey(guid);
    if (keyPath.isEmpty()) return detected;
    const std::array<QString, 7> propertyNames{{
        QStringLiteral("*InterruptModeration"), QStringLiteral("*EEE"),
        QStringLiteral("*GreenEthernet"), QStringLiteral("*LsoV2IPv4"),
        QStringLiteral("*RscIPv4"), QStringLiteral("*RSS"),
        QStringLiteral("*FlowControl")
    }};
    HKEY key = nullptr;
    const std::wstring nativePath = keyPath.toStdWString();
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, nativePath.c_str(), 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS)
        return detected;
    for (const QString &property : propertyNames) {
        const std::wstring nativeName = property.toStdWString();
        DWORD type = 0;
        DWORD bytes = 0;
        const LONG queryResult = RegQueryValueExW(key, nativeName.c_str(), nullptr, &type, nullptr, &bytes);
        if (queryResult == ERROR_SUCCESS || queryResult == ERROR_MORE_DATA)
            detected.push_back(property);
    }
    RegCloseKey(key);
    return detected;
}

bool validDnsStackSnapshot(const QJsonObject &stack)
{
    if (!stack.value(QStringLiteral("nameServer")).isString() ||
        !stack.value(QStringLiteral("dohProperties")).isArray() ||
        !stack.value(QStringLiteral("version3")).isBool())
        return false;

    const QString rawServers = stack.value(QStringLiteral("nameServer")).toString().trimmed();
    QStringList servers;
    if (!rawServers.isEmpty()) {
        servers = rawServers.split(QRegularExpression(QStringLiteral("[,\\s]+")), Qt::SkipEmptyParts);
        if (servers.size() > 8) return false;
        for (const QString &server : servers) {
            QHostAddress address;
            if (!address.setAddress(server) ||
                address.protocol() != QAbstractSocket::IPv4Protocol)
                return false;
        }
    }

    const QJsonArray properties = stack.value(QStringLiteral("dohProperties")).toArray();
    if (!stack.value(QStringLiteral("version3")).toBool() && !properties.isEmpty())
        return false;
    if (properties.size() > servers.size()) return false;
    QSet<int> seenServerIndexes;
    for (const QJsonValue &value : properties) {
        if (!value.isObject()) return false;
        const QJsonObject item = value.toObject();
        const int serverIndex = item.value(QStringLiteral("serverIndex")).toInt(-1);
        const int type = item.value(QStringLiteral("type")).toInt(-1);
        const QString templateUri = item.value(QStringLiteral("template")).toString();
        const qulonglong flags = item.value(QStringLiteral("flags")).toVariant().toULongLong();
        if (serverIndex < 0 || serverIndex >= servers.size() || type != 1 ||
            (flags & ~0xfull) != 0 || seenServerIndexes.contains(serverIndex))
            return false;
        seenServerIndexes.insert(serverIndex);
        const bool automatic = (flags & 0x1ull) != 0;
        const bool enabled = (flags & 0x2ull) != 0;
        const bool fallback = (flags & 0x4ull) != 0;
        const bool autoUpgrade = (flags & 0x8ull) != 0;
        if (automatic && enabled) return false;
        if (!automatic && !enabled) return false;
        if ((fallback || autoUpgrade) && !automatic && !enabled) return false;
        if (enabled && (!templateUri.startsWith(QStringLiteral("https://"), Qt::CaseInsensitive) ||
                        templateUri.size() > 2048))
            return false;
        if (automatic && !templateUri.isEmpty()) return false;
    }
    return true;
}

bool validDnsSnapshot(const QJsonObject &snapshot)
{
    return snapshot.value(QStringLiteral("ipv4")).isObject() &&
           validDnsStackSnapshot(snapshot.value(QStringLiteral("ipv4")).toObject());
}

// A API DNS de versão 3 permite preservar as opções DoH na cópia de restauro.
// As estruturas locais mantêm o ABI descrito em netioapi.h e as funções são
// resolvidas dinamicamente para continuar compatível com Windows 10 22H2.
struct DnsDohServerSettingsLocal {
    PWSTR templateUri = nullptr;
    ULONG64 flags = 0;
};

union DnsServerPropertyUnionLocal {
    DnsDohServerSettingsLocal *dohSettings;
    void *dotSettings;
};

struct DnsServerPropertyLocal {
    ULONG version = 1;
    ULONG serverIndex = 0;
    ULONG type = 1; // DnsServerDohProperty
    DnsServerPropertyUnionLocal property{};
};

struct DnsInterfaceSettings3Local {
    ULONG version = 3;
    ULONG64 flags = 0;
    PWSTR domain = nullptr;
    PWSTR nameServer = nullptr;
    PWSTR searchList = nullptr;
    ULONG registrationEnabled = 0;
    ULONG registerAdapterName = 0;
    ULONG enableLlmnr = 0;
    ULONG queryAdapterName = 0;
    PWSTR profileNameServer = nullptr;
    ULONG disableUnconstrainedQueries = 0;
    PWSTR supplementalSearchList = nullptr;
    ULONG serverPropertiesCount = 0;
    DnsServerPropertyLocal *serverProperties = nullptr;
    ULONG profileServerPropertiesCount = 0;
    DnsServerPropertyLocal *profileServerProperties = nullptr;
};

struct DnsInterfaceSettings1Local {
    ULONG version = 1;
    ULONG64 flags = 0;
    PWSTR domain = nullptr;
    PWSTR nameServer = nullptr;
    PWSTR searchList = nullptr;
    ULONG registrationEnabled = 0;
    ULONG registerAdapterName = 0;
    ULONG enableLlmnr = 0;
    ULONG queryAdapterName = 0;
    PWSTR profileNameServer = nullptr;
};

using GetInterfaceDnsSettingsFn = DWORD (WINAPI *)(GUID, void *);
using SetInterfaceDnsSettingsFn = DWORD (WINAPI *)(GUID, const void *);
using FreeInterfaceDnsSettingsFn = void (WINAPI *)(void *);

struct DnsApi {
    HMODULE module = nullptr;
    GetInterfaceDnsSettingsFn getSettings = nullptr;
    SetInterfaceDnsSettingsFn setSettings = nullptr;
    FreeInterfaceDnsSettingsFn freeSettings = nullptr;
    bool available() const { return getSettings && setSettings && freeSettings; }
};

DnsApi dnsApi()
{
    DnsApi api;
    api.module = GetModuleHandleW(L"iphlpapi.dll");
    if (!api.module) api.module = LoadLibraryW(L"iphlpapi.dll");
    if (!api.module) return api;
    api.getSettings = reinterpret_cast<GetInterfaceDnsSettingsFn>(GetProcAddress(api.module, "GetInterfaceDnsSettings"));
    api.setSettings = reinterpret_cast<SetInterfaceDnsSettingsFn>(GetProcAddress(api.module, "SetInterfaceDnsSettings"));
    api.freeSettings = reinterpret_cast<FreeInterfaceDnsSettingsFn>(GetProcAddress(api.module, "FreeInterfaceDnsSettings"));
    return api;
}

struct DnsStackSnapshot {
    bool version3 = false;
    QString nameServer;
    QVariantList dohProperties;
};

bool captureDnsStack(const DnsApi &api, const GUID &guid,
                     DnsStackSnapshot &snapshot, QString &error)
{
    snapshot = {};
    if (!api.available()) {
        error = QStringLiteral("A API DNS do Windows não está disponível nesta versão.");
        return false;
    }

    DnsInterfaceSettings3Local settings3{};
    settings3.version = 3;
    DWORD result = api.getSettings(guid, &settings3);
    if (result == NO_ERROR) {
        snapshot.version3 = true;
        if (settings3.serverPropertiesCount > 8 ||
            (settings3.serverPropertiesCount > 0 && !settings3.serverProperties)) {
            api.freeSettings(&settings3);
            error = QStringLiteral("O Windows devolveu uma lista de propriedades DNS inválida.");
            return false;
        }
        if (settings3.nameServer)
            snapshot.nameServer = QString::fromWCharArray(settings3.nameServer);
        for (ULONG i = 0; i < settings3.serverPropertiesCount; ++i) {
            const DnsServerPropertyLocal &property = settings3.serverProperties[i];
            QVariantMap item;
            item.insert(QStringLiteral("serverIndex"), static_cast<int>(property.serverIndex));
            item.insert(QStringLiteral("type"), static_cast<int>(property.type));
            if (property.type == 1 && property.property.dohSettings) {
                const DnsDohServerSettingsLocal *doh = property.property.dohSettings;
                item.insert(QStringLiteral("template"), doh->templateUri ? QString::fromWCharArray(doh->templateUri) : QString());
                item.insert(QStringLiteral("flags"), static_cast<qulonglong>(doh->flags));
            }
            snapshot.dohProperties.push_back(item);
        }
        api.freeSettings(&settings3);
        return true;
    }

    // Windows 10 22H2 pode não expor SETTINGS3. A configuração DNS normal
    // continua disponível através da versão 1; DoH só é usado quando suportado.
    DnsInterfaceSettings1Local settings1{};
    settings1.version = 1;
    result = api.getSettings(guid, &settings1);
    if (result != NO_ERROR) {
        error = formatWinError(result);
        return false;
    }
    snapshot.version3 = false;
    if (settings1.nameServer)
        snapshot.nameServer = QString::fromWCharArray(settings1.nameServer);
    api.freeSettings(&settings1);
    return true;
}

bool setDnsStack(const DnsApi &api, const GUID &guid,
                 const QString &servers, const QString &dohTemplate, QString &error)
{
    const QString cleanedServers = servers.trimmed();
    std::wstring serverNative = cleanedServers.toStdWString();
    if (!api.available()) {
        error = QStringLiteral("A API DNS do Windows não está disponível nesta versão.");
        return false;
    }

    if (!dohTemplate.isEmpty()) {
        std::wstring templateNative = dohTemplate.toStdWString();
        std::vector<DnsDohServerSettingsLocal> dohSettings(2);
        std::vector<DnsServerPropertyLocal> properties(2);
        for (std::size_t i = 0; i < properties.size(); ++i) {
            dohSettings[i].templateUri = templateNative.data();
            dohSettings[i].flags = 0x0002; // Enable; fallback UDP não é permitido.
            properties[i].version = 1;
            properties[i].serverIndex = static_cast<ULONG>(i);
            properties[i].type = 1;
            properties[i].property.dohSettings = &dohSettings[i];
        }
        DnsInterfaceSettings3Local settings{};
        settings.version = 3;
        settings.flags = 0x0002ull | 0x1000ull;
        settings.nameServer = serverNative.data();
        settings.serverPropertiesCount = static_cast<ULONG>(properties.size());
        settings.serverProperties = properties.data();
        const DWORD result = api.setSettings(guid, &settings);
        if (result != NO_ERROR) {
            error = formatWinError(result);
            return false;
        }
        return true;
    }

    // Para IPv4, a versão 3 com lista vazia remove propriedades DoH anteriores.
    DnsInterfaceSettings3Local settings3{};
    settings3.version = 3;
    settings3.flags = 0x0002ull | 0x1000ull;
    settings3.nameServer = cleanedServers.isEmpty() ? nullptr : serverNative.data();
    settings3.serverPropertiesCount = 0;
    settings3.serverProperties = nullptr;
    DWORD result = api.setSettings(guid, &settings3);
    if (result == NO_ERROR)
        return true;

    // Windows 10 22H2 pode expor a API base sem aceitar SETTINGS3. Nesse caso
    // aplica-se DNS normal pela versão 1; DoH nunca é simulado como activo.
    if (result != ERROR_INVALID_PARAMETER && result != ERROR_NOT_SUPPORTED && result != ERROR_PROC_NOT_FOUND) {
        error = formatWinError(result);
        return false;
    }

    DnsInterfaceSettings1Local settings1{};
    settings1.version = 1;
    settings1.flags = 0x0002ull;
    settings1.nameServer = cleanedServers.isEmpty() ? nullptr : serverNative.data();
    result = api.setSettings(guid, &settings1);
    if (result != NO_ERROR) {
        error = formatWinError(result);
        return false;
    }
    return true;
}

bool sameAddressList(const QString &left, const QString &right)
{
    const QStringList a = splitAddresses(left);
    const QStringList b = splitAddresses(right);
    if (a.size() != b.size()) return false;
    for (qsizetype i = 0; i < a.size(); ++i) {
        QHostAddress first, second;
        if (!first.setAddress(a[i]) || !second.setAddress(b[i]) || first != second)
            return false;
    }
    return true;
}

bool sameDohProperties(const QVariantList &actual, const QJsonArray &expected)
{
    if (actual.size() != expected.size()) return false;
    for (const QJsonValue &savedValue : expected) {
        if (!savedValue.isObject()) return false;
        const QJsonObject saved = savedValue.toObject();
        const int savedIndex = saved.value(QStringLiteral("serverIndex")).toInt(-1);
        bool found = false;
        for (const QVariant &currentValue : actual) {
            const QVariantMap current = currentValue.toMap();
            if (variantIntOr(current.value(QStringLiteral("serverIndex")), -1) != savedIndex)
                continue;
            const qulonglong savedFlags = saved.value(QStringLiteral("flags")).toVariant().toULongLong();
            const qulonglong currentFlags = current.value(QStringLiteral("flags")).toULongLong();
            if (variantIntOr(current.value(QStringLiteral("type")), -1) != saved.value(QStringLiteral("type")).toInt(-1) ||
                current.value(QStringLiteral("template")).toString() != saved.value(QStringLiteral("template")).toString() ||
                currentFlags != savedFlags)
                return false;
            found = true;
            break;
        }
        if (!found) return false;
    }
    return true;
}

bool restoreDnsStack(const DnsApi &api, const GUID &guid,
                     const QJsonObject &snapshot, QString &error)
{
    const QString originalServers = snapshot.value(QStringLiteral("nameServer")).toString();
    const QJsonArray savedProperties = snapshot.value(QStringLiteral("dohProperties")).toArray();
    const bool originalUsedV3 = snapshot.value(QStringLiteral("version3")).toBool(false);
    if (originalUsedV3) {
        if (!api.available()) {
            error = QStringLiteral("A API DNS necessária para restaurar o DoH não está disponível.");
            return false;
        }
        std::wstring serverNative = originalServers.toStdWString();
        std::vector<std::wstring> templates;
        std::vector<DnsDohServerSettingsLocal> dohSettings;
        std::vector<DnsServerPropertyLocal> properties;
        templates.reserve(static_cast<std::size_t>(savedProperties.size()));
        dohSettings.resize(static_cast<std::size_t>(savedProperties.size()));
        properties.resize(static_cast<std::size_t>(savedProperties.size()));
        for (qsizetype i = 0; i < savedProperties.size(); ++i) {
            const QJsonObject item = savedProperties.at(i).toObject();
            templates.push_back(item.value(QStringLiteral("template")).toString().toStdWString());
            DnsDohServerSettingsLocal &doh = dohSettings[static_cast<std::size_t>(i)];
            doh.templateUri = templates.back().empty() ? nullptr : templates.back().data();
            doh.flags = item.value(QStringLiteral("flags")).toVariant().toULongLong();
            DnsServerPropertyLocal &property = properties[static_cast<std::size_t>(i)];
            property.version = 1;
            property.serverIndex = static_cast<ULONG>(item.value(QStringLiteral("serverIndex")).toInt());
            property.type = static_cast<ULONG>(item.value(QStringLiteral("type")).toInt());
            property.property.dohSettings = &doh;
        }
        DnsInterfaceSettings3Local settings{};
        settings.version = 3;
        settings.flags = 0x0002ull | 0x1000ull;
        settings.nameServer = originalServers.isEmpty() ? nullptr : serverNative.data();
        settings.serverPropertiesCount = static_cast<ULONG>(properties.size());
        settings.serverProperties = properties.empty() ? nullptr : properties.data();
        const DWORD result = api.setSettings(guid, &settings);
        if (result != NO_ERROR) {
            error = formatWinError(result);
            return false;
        }
        DnsStackSnapshot restored;
        if (!captureDnsStack(api, guid, restored, error)) return false;
        if (!sameAddressList(restored.nameServer, originalServers) ||
            !sameDohProperties(restored.dohProperties, savedProperties)) {
            error = QStringLiteral("O Windows não confirmou integralmente o DNS/DoH original.");
            return false;
        }
        return true;
    }
    if (!setDnsStack(api, guid, originalServers, QString(), error)) return false;
    DnsStackSnapshot restored;
    if (!captureDnsStack(api, guid, restored, error)) return false;
    if (!sameAddressList(restored.nameServer, originalServers) ||
        !restored.dohProperties.isEmpty()) {
        error = QStringLiteral("O Windows não confirmou a reposição do DNS original.");
        return false;
    }
    return true;
}

bool verifyDnsStack(const DnsApi &api, const GUID &guid,
                    const QString &expectedServers, const QString &expectedTemplate,
                    QString &error)
{
    DnsStackSnapshot current;
    if (!captureDnsStack(api, guid, current, error)) return false;

    const QStringList expected = splitAddresses(expectedServers);
    if (!sameAddressList(current.nameServer, expectedServers)) {
        error = QStringLiteral("A verificação DNS encontrou servidores diferentes dos solicitados.");
        return false;
    }

    if (expectedTemplate.isEmpty()) {
        if (!current.dohProperties.isEmpty()) {
            error = QStringLiteral("O Windows manteve propriedades DoH que deveriam ter sido removidas.");
            return false;
        }
        return true;
    }

    if (!current.version3 || current.dohProperties.size() != expected.size()) {
        error = QStringLiteral("O Windows não confirmou as propriedades DNS over HTTPS.");
        return false;
    }
    QSet<int> seenIndexes;
    for (const QVariant &propertyValue : current.dohProperties) {
        const QVariantMap property = propertyValue.toMap();
        const int index = variantIntOr(property.value(QStringLiteral("serverIndex")), -1);
        const qulonglong flags = property.value(QStringLiteral("flags")).toULongLong();
        if (index < 0 || index >= expected.size() || seenIndexes.contains(index) ||
            variantIntOr(property.value(QStringLiteral("type")), -1) != 1 ||
            property.value(QStringLiteral("template")).toString() != expectedTemplate ||
            (flags & 0x2ull) == 0 || (flags & 0x5ull) != 0) {
            error = QStringLiteral("As opções DoH devolvidas pelo Windows não correspondem à configuração solicitada.");
            return false;
        }
        seenIndexes.insert(index);
    }
    if (seenIndexes.size() != expected.size()) {
        error = QStringLiteral("Nem todos os servidores DNS têm DoH confirmado.");
        return false;
    }
    return true;
}

template <typename T>
class ComPtr final {
public:
    ComPtr() = default;
    ~ComPtr() { reset(); }
    ComPtr(const ComPtr &) = delete;
    ComPtr &operator=(const ComPtr &) = delete;
    T **put() { reset(); return &value; }
    T *get() const { return value; }
    void reset() { if (value) { value->Release(); value = nullptr; } }
private:
    T *value = nullptr;
};

class ComScope final {
public:
    ComScope() : result(CoInitializeEx(nullptr, COINIT_MULTITHREADED)), owns(SUCCEEDED(result))
    {
        if (result == RPC_E_CHANGED_MODE) {
            result = S_OK;
            owns = false;
        }
    }
    ~ComScope() { if (owns) CoUninitialize(); }
    bool ok() const { return SUCCEEDED(result); }
    HRESULT resultCode() const { return result; }
private:
    HRESULT result;
    bool owns;
};

bool connectStandardCimv2(ComScope &com, ComPtr<IWbemServices> &services, QString &error)
{
    if (!com.ok()) {
        error = formatHresult(com.resultCode());
        return false;
    }
    const HRESULT security = CoInitializeSecurity(nullptr, -1, nullptr, nullptr,
        RPC_C_AUTHN_LEVEL_DEFAULT, RPC_C_IMP_LEVEL_IMPERSONATE, nullptr, EOAC_NONE, nullptr);
    if (FAILED(security) && security != RPC_E_TOO_LATE) {
        error = formatHresult(security);
        return false;
    }
    ComPtr<IWbemLocator> locator;
    HRESULT hr = CoCreateInstance(CLSID_WbemLocator, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_IWbemLocator, reinterpret_cast<void **>(locator.put()));
    if (FAILED(hr)) {
        error = formatHresult(hr);
        return false;
    }
    BSTR nameSpace = SysAllocString(L"ROOT\\StandardCimv2");
    if (!nameSpace) {
        error = QStringLiteral("Não foi possível alocar o namespace WMI.");
        return false;
    }
    hr = locator.get()->ConnectServer(nameSpace, nullptr, nullptr, nullptr, 0, nullptr, nullptr,
                                      services.put());
    SysFreeString(nameSpace);
    if (FAILED(hr)) {
        error = formatHresult(hr);
        return false;
    }
    hr = CoSetProxyBlanket(services.get(), RPC_C_AUTHN_WINNT, RPC_C_AUTHZ_NONE, nullptr,
                           RPC_C_AUTHN_LEVEL_CALL, RPC_C_IMP_LEVEL_IMPERSONATE, nullptr, EOAC_NONE);
    if (FAILED(hr)) {
        error = formatHresult(hr);
        return false;
    }
    return true;
}

bool getByteProperty(IWbemClassObject *object, const wchar_t *name, int &value)
{
    VARIANT variant;
    VariantInit(&variant);
    const HRESULT hr = object->Get(name, 0, &variant, nullptr, nullptr);
    if (FAILED(hr)) {
        VariantClear(&variant);
        return false;
    }
    VARIANT convertedValue;
    VariantInit(&convertedValue);
    const HRESULT converted = VariantChangeType(&convertedValue, &variant, 0, VT_UI1);
    if (SUCCEEDED(converted)) value = static_cast<int>(convertedValue.bVal);
    VariantClear(&convertedValue);
    VariantClear(&variant);
    return SUCCEEDED(converted);
}

bool updateTcpAutotuningWmi(const QString &settingName, int targetValue, QString &error)
{
    ComScope com;
    ComPtr<IWbemServices> services;
    if (!connectStandardCimv2(com, services, error)) return false;

    const QString query = QStringLiteral("SELECT * FROM MSFT_NetTCPSetting WHERE SettingName='%1'").arg(settingName);
    BSTR language = SysAllocString(L"WQL");
    BSTR queryText = SysAllocString(reinterpret_cast<const OLECHAR *>(query.utf16()));
    if (!language || !queryText) {
        if (language) SysFreeString(language);
        if (queryText) SysFreeString(queryText);
        error = QStringLiteral("Não foi possível preparar a consulta WMI.");
        return false;
    }
    ComPtr<IEnumWbemClassObject> enumerator;
    HRESULT hr = services.get()->ExecQuery(language, queryText,
        WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY, nullptr, enumerator.put());
    SysFreeString(language);
    SysFreeString(queryText);
    if (FAILED(hr)) {
        error = formatHresult(hr);
        return false;
    }

    ComPtr<IWbemClassObject> instance;
    ULONG returned = 0;
    hr = enumerator.get()->Next(5000, 1, instance.put(), &returned);
    if (FAILED(hr) || returned == 0 || !instance.get()) {
        error = QStringLiteral("O perfil TCP '%1' não existe neste Windows.").arg(settingName);
        return false;
    }

    VARIANT value;
    VariantInit(&value);
    value.vt = VT_UI1;
    value.bVal = static_cast<BYTE>(targetValue);
    hr = instance.get()->Put(L"AutoTuningLevelLocal", 0, &value, CIM_UINT8);
    VariantClear(&value);
    if (FAILED(hr)) {
        error = formatHresult(hr);
        return false;
    }

    hr = services.get()->PutInstance(instance.get(), WBEM_FLAG_UPDATE_ONLY, nullptr, nullptr);
    if (FAILED(hr)) {
        error = formatHresult(hr);
        return false;
    }

    // Confirmação independente através de uma segunda consulta ao provider.
    BSTR verifyLanguage = SysAllocString(L"WQL");
    BSTR verifyQuery = SysAllocString(reinterpret_cast<const OLECHAR *>(query.utf16()));
    ComPtr<IEnumWbemClassObject> verifyEnumerator;
    if (!verifyLanguage || !verifyQuery) {
        if (verifyLanguage) SysFreeString(verifyLanguage);
        if (verifyQuery) SysFreeString(verifyQuery);
        error = QStringLiteral("Não foi possível preparar a verificação WMI.");
        return false;
    }
    hr = services.get()->ExecQuery(verifyLanguage, verifyQuery,
        WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY, nullptr, verifyEnumerator.put());
    SysFreeString(verifyLanguage);
    SysFreeString(verifyQuery);
    if (SUCCEEDED(hr)) {
        ComPtr<IWbemClassObject> verify;
        returned = 0;
        hr = verifyEnumerator.get()->Next(5000, 1, verify.put(), &returned);
        if (SUCCEEDED(hr) && returned > 0 && verify.get()) {
            int readBack = -1;
            if (getByteProperty(verify.get(), L"AutoTuningLevelLocal", readBack) && readBack == targetValue)
                return true;
        }
    }
    error = QStringLiteral("O provider WMI não confirmou o valor TCP. A configuração pode ser gerida por política.");
    return false;
}

QVariantMap pingOnce(const QString &target, int timeoutMs)
{
    QVariantMap result;
    result.insert(QStringLiteral("target"), target);
    result.insert(QStringLiteral("timestamp"), QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs));
#ifdef _WIN32
    QHostAddress address;
    if (!address.setAddress(target)) {
        const QHostInfo info = QHostInfo::fromName(target);
        for (const QHostAddress &candidate : info.addresses()) {
            if (candidate.protocol() == QAbstractSocket::IPv4Protocol) {
                address = candidate;
                break;
            }
        }
    }
    if (address.protocol() != QAbstractSocket::IPv4Protocol) {
        result.insert(QStringLiteral("success"), false);
        result.insert(QStringLiteral("error"), QStringLiteral("Não foi possível resolver um endereço IPv4 para o destino."));
        return result;
    }

    in_addr destination{};
    const std::wstring addressText = address.toString().toStdWString();
    if (InetPtonW(AF_INET, addressText.c_str(), &destination) != 1) {
        result.insert(QStringLiteral("success"), false);
        result.insert(QStringLiteral("error"), QStringLiteral("Endereço IPv4 inválido."));
        return result;
    }

    HANDLE handle = IcmpCreateFile();
    if (handle == INVALID_HANDLE_VALUE) {
        result.insert(QStringLiteral("success"), false);
        result.insert(QStringLiteral("error"), formatWinError(GetLastError()));
        return result;
    }
    const QByteArray payload("VYTRIX-NET-MONITOR", 18);
    std::array<char, sizeof(ICMP_ECHO_REPLY) + 64> replyBuffer{};
    const DWORD received = IcmpSendEcho(handle, destination.S_un.S_addr,
        const_cast<char *>(payload.constData()), static_cast<WORD>(payload.size()), nullptr,
        replyBuffer.data(), static_cast<DWORD>(replyBuffer.size()), static_cast<DWORD>(timeoutMs));
    if (received > 0) {
        const auto *reply = reinterpret_cast<const ICMP_ECHO_REPLY *>(replyBuffer.data());
        result.insert(QStringLiteral("success"), reply->Status == IP_SUCCESS);
        result.insert(QStringLiteral("latency"), static_cast<double>(reply->RoundTripTime));
        if (reply->Status != IP_SUCCESS)
            result.insert(QStringLiteral("error"), formatWinError(reply->Status));
    } else {
        result.insert(QStringLiteral("success"), false);
        result.insert(QStringLiteral("error"), formatWinError(GetLastError()));
    }
    IcmpCloseHandle(handle);
#else
    Q_UNUSED(timeoutMs)
    result.insert(QStringLiteral("success"), false);
    result.insert(QStringLiteral("error"), QStringLiteral("O monitor ICMP só está disponível no Windows."));
#endif
    return result;
}

QVariantMap benchmarkDnsServer(const QString &resolverAddress, const QString &sourceAddress)
{
    QVariantMap result;
    result.insert(QStringLiteral("resolver"), resolverAddress);
    result.insert(QStringLiteral("source"), sourceAddress);
    result.insert(QStringLiteral("total"), 20);
#ifdef _WIN32
    QHostAddress source;
    if (!source.setAddress(sourceAddress) || source.protocol() != QAbstractSocket::IPv4Protocol ||
        source.isNull() || source.isLoopback() || source.isLinkLocal() || source.isMulticast()) {
        result.insert(QStringLiteral("success"), false);
        result.insert(QStringLiteral("error"), QStringLiteral("O adaptador seleccionado não tem um endereço IPv4 unicast adequado para o benchmark."));
        return result;
    }
    QHostAddress resolver;
    if (!resolver.setAddress(resolverAddress) || resolver.protocol() != QAbstractSocket::IPv4Protocol) {
        result.insert(QStringLiteral("success"), false);
        result.insert(QStringLiteral("error"), QStringLiteral("O benchmark DNS requer um endereço IPv4 válido."));
        return result;
    }
    static const std::array<QString, 10> domains{{
        QStringLiteral("example.com"), QStringLiteral("www.microsoft.com"),
        QStringLiteral("www.cloudflare.com"), QStringLiteral("github.com"),
        QStringLiteral("wikipedia.org"), QStringLiteral("www.google.com"),
        QStringLiteral("www.youtube.com"), QStringLiteral("steamcommunity.com"),
        QStringLiteral("epicgames.com"), QStringLiteral("discord.com")
    }};
    QList<double> latencies;
    int failures = 0;
    int bindFailures = 0;
    QString bindError;
    for (int i = 0; i < 20; ++i) {
        QUdpSocket socket;
        if (!socket.bind(source, 0)) {
            ++failures;
            ++bindFailures;
            bindError = socket.errorString();
            continue;
        }
        const quint16 id = static_cast<quint16>(QRandomGenerator::global()->generate() & 0xffffu);
        QByteArray packet(12, '\0');
        packet[0] = static_cast<char>((id >> 8) & 0xff);
        packet[1] = static_cast<char>(id & 0xff);
        packet[2] = 0x01; // recursion desired
        packet[5] = 0x01; // QDCOUNT = 1
        const QString domain = domains[static_cast<std::size_t>(i) % domains.size()];
        const QStringList labels = domain.split(QLatin1Char('.'));
        bool valid = true;
        for (const QString &label : labels) {
            const QByteArray bytes = label.toLatin1();
            if (bytes.isEmpty() || bytes.size() > 63) { valid = false; break; }
            packet.append(static_cast<char>(bytes.size()));
            packet.append(bytes);
        }
        if (!valid) { ++failures; continue; }
        packet.append('\0');
        packet.append(char(0)); packet.append(char(1)); // A
        packet.append(char(0)); packet.append(char(1)); // IN

        QElapsedTimer timer;
        timer.start();
        if (socket.writeDatagram(packet, resolver, 53) != packet.size() || !socket.waitForReadyRead(900)) {
            ++failures;
            continue;
        }
        QByteArray response;
        bool accepted = false;
        while (socket.hasPendingDatagrams()) {
            response.resize(static_cast<qsizetype>(socket.pendingDatagramSize()));
            QHostAddress responseAddress;
            quint16 responsePort = 0;
            const qint64 receivedBytes = socket.readDatagram(response.data(), response.size(),
                                                              &responseAddress, &responsePort);
            if (receivedBytes >= 12 && responseAddress == resolver && responsePort == 53) {
                const quint16 responseId = (static_cast<quint16>(static_cast<quint8>(response[0])) << 8) |
                                           static_cast<quint8>(response[1]);
                const quint8 flags = static_cast<quint8>(response[2]);
                const quint8 rcode = static_cast<quint8>(response[3]) & 0x0f;
                const quint16 answerCount = (static_cast<quint16>(static_cast<quint8>(response[6])) << 8) |
                                            static_cast<quint8>(response[7]);
                if (responseId == id && (flags & 0x80) != 0 && rcode == 0 && answerCount > 0) {
                    accepted = true;
                    break;
                }
            }
        }
        if (accepted)
            latencies.push_back(static_cast<double>(timer.nsecsElapsed()) / 1000000.0);
        else
            ++failures;
    }

    std::sort(latencies.begin(), latencies.end());
    double median = 0.0;
    if (!latencies.isEmpty()) {
        const qsizetype middle = latencies.size() / 2;
        median = latencies.size() % 2 == 0
            ? (latencies[middle - 1] + latencies[middle]) / 2.0
            : latencies[middle];
    }
    const int successes = latencies.size();
    result.insert(QStringLiteral("success"), successes > 0);
    result.insert(QStringLiteral("medianMs"), median);
    result.insert(QStringLiteral("successes"), successes);
    result.insert(QStringLiteral("failures"), failures);
    result.insert(QStringLiteral("packetLoss"), 100.0 * failures / 20.0);
    result.insert(QStringLiteral("testedAt"), QDateTime::currentDateTime().toString(Qt::ISODateWithMs));
    if (successes == 0) {
        result.insert(QStringLiteral("error"), bindFailures == 20
            ? QStringLiteral("Não foi possível vincular o benchmark ao IPv4 do adaptador: %1").arg(bindError)
            : QStringLiteral("O servidor não respondeu às 20 consultas DNS."));
    }
#else
    result.insert(QStringLiteral("success"), false);
    result.insert(QStringLiteral("error"), QStringLiteral("O benchmark DNS só está disponível no Windows."));
#endif
    return result;
}

#endif // _WIN32

} // namespace

NetworkManager::NetworkManager(const QString &stateFile, QObject *parent)
    : QObject(parent), m_stateFile(stateFile)
{
    m_monitorTimer.setInterval(1000);
    connect(&m_monitorTimer, &QTimer::timeout, this, &NetworkManager::queuePingSample);
    connect(&m_pingWatcher, &QFutureWatcher<QVariantMap>::finished, this, [this] {
        appendPingSample(m_pingWatcher.result());
    });
    connect(&m_dnsWatcher, &QFutureWatcher<QVariantMap>::finished, this, [this] {
        m_dnsBenchmark = m_dnsWatcher.result();
        setBusy(false);
        emit dnsBenchmarkChanged();
        if (m_dnsBenchmark.value(QStringLiteral("success")).toBool()) {
            setStatus(QStringLiteral("Benchmark DNS concluído"));
            emit operationFinished(true, QStringLiteral("Benchmark DNS"),
                QStringLiteral("Mediana: %1 ms · Perda: %2% (%3/20 respostas).")
                    .arg(m_dnsBenchmark.value(QStringLiteral("medianMs")).toDouble(), 0, 'f', 1)
                    .arg(m_dnsBenchmark.value(QStringLiteral("packetLoss")).toDouble(), 0, 'f', 1)
                    .arg(m_dnsBenchmark.value(QStringLiteral("successes")).toInt()));
        } else {
            setStatus(m_dnsBenchmark.value(QStringLiteral("error")).toString());
            emit operationFinished(false, QStringLiteral("Benchmark DNS"), status());
        }
    });

    if (!loadState()) {
        // O modo de diagnóstico continua disponível; todas as alterações ficam bloqueadas.
        m_stateReady = false;
    }
    refreshAdapters();
    refreshTcpSettings();
}

bool NetworkManager::isAdmin() const
{
    return Elevation::isAdmin();
}

bool NetworkManager::loadState()
{
    QFile file(m_stateFile);
    if (!file.exists()) {
        m_state = QJsonObject{{QStringLiteral("schema"), 1},
                              {QStringLiteral("dnsSnapshots"), QJsonObject{}},
                              {QStringLiteral("adapterSnapshots"), QJsonObject{}},
                              {QStringLiteral("tcpSnapshots"), QJsonObject{}},
                              {QStringLiteral("qosSnapshots"), QJsonObject{}}};
        QString error;
        if (!saveState(&error)) {
            m_stateError = error;
            return false;
        }
        m_stateReady = true;
        return true;
    }
    if (!file.open(QIODevice::ReadOnly)) {
        m_stateError = file.errorString();
        return false;
    }
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject() ||
        document.object().value(QStringLiteral("schema")).toInt() != 1) {
        m_stateError = QStringLiteral("O ficheiro de estado de rede está inválido (%1). As alterações ficam bloqueadas.")
                           .arg(parseError.errorString());
        return false;
    }
    QJsonObject root = document.object();
    const bool validSections = root.value(QStringLiteral("dnsSnapshots")).isObject() &&
                               root.value(QStringLiteral("adapterSnapshots")).isObject() &&
                               root.value(QStringLiteral("tcpSnapshots")).isObject();
    if (!validSections) {
        m_stateError = QStringLiteral("O ficheiro de estado de rede não contém todas as secções de snapshots. As alterações ficam bloqueadas.");
        return false;
    }
    if (!root.value(QStringLiteral("qosSnapshots")).isObject())
        root.insert(QStringLiteral("qosSnapshots"), QJsonObject{});
    m_state = root;
    m_gameTrafficPriority = m_state.value(QStringLiteral("qosSnapshots")).toObject()
                                .value(QStringLiteral("enabled")).toBool();
    if (m_gameTrafficPriority)
        m_gameTrafficStatus = QStringLiteral("Prioridade local de jogo ativa");
    m_stateReady = true;
    m_stateError.clear();
    return true;
}

bool NetworkManager::saveState(QString *error) const
{
    const QFileInfo info(m_stateFile);
    QDir directory = info.dir();
    if (!directory.exists() && !directory.mkpath(QStringLiteral("."))) {
        if (error) *error = QStringLiteral("Não foi possível criar a pasta de estado.");
        return false;
    }
    QSaveFile file(m_stateFile);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error) *error = file.errorString();
        return false;
    }
    const QByteArray data = QJsonDocument(m_state).toJson(QJsonDocument::Indented);
    if (file.write(data) != data.size()) {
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

bool NetworkManager::ensureStateReady(const QString &title)
{
    if (m_stateReady) return true;
    emit operationFinished(false, title,
        QStringLiteral("O estado local de rede não pode ser lido. As alterações foram bloqueadas para proteger os valores originais: %1")
            .arg(m_stateError));
    return false;
}

void NetworkManager::setStatus(const QString &statusValue)
{
    if (m_status == statusValue) return;
    m_status = statusValue;
    emit statusChanged();
}

void NetworkManager::setBusy(bool value)
{
    if (m_busy == value) return;
    m_busy = value;
    emit busyChanged();
}

void NetworkManager::refresh()
{
    refreshAdapters();
    refreshTcpSettings();
    setStatus(QStringLiteral("Informação de rede atualizada"));
}

void NetworkManager::refreshAdapters()
{
    QVariantList list;
#ifdef _WIN32
    ULONG size = 16 * 1024;
    std::vector<BYTE> buffer(size);
    ULONG result = GetAdaptersAddresses(AF_UNSPEC,
        GAA_FLAG_INCLUDE_PREFIX | GAA_FLAG_INCLUDE_GATEWAYS, nullptr,
        reinterpret_cast<IP_ADAPTER_ADDRESSES *>(buffer.data()), &size);
    if (result == ERROR_BUFFER_OVERFLOW) {
        buffer.resize(size);
        result = GetAdaptersAddresses(AF_UNSPEC,
            GAA_FLAG_INCLUDE_PREFIX | GAA_FLAG_INCLUDE_GATEWAYS, nullptr,
            reinterpret_cast<IP_ADAPTER_ADDRESSES *>(buffer.data()), &size);
    }
    if (result != NO_ERROR) {
        setStatus(QStringLiteral("Não foi possível enumerar os adaptadores: %1").arg(formatWinError(result)));
        return;
    }

    auto *adapter = reinterpret_cast<IP_ADAPTER_ADDRESSES *>(buffer.data());
    const DnsApi interfaceDnsApi = dnsApi();
    for (; adapter; adapter = adapter->Next) {
        if (adapter->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;
        GUID guid{};
        const bool hasGuid = ConvertInterfaceLuidToGuid(&adapter->Luid, &guid) == NO_ERROR;
        const QString guidText = hasGuid ? guidToString(guid) : QString();
        QVariantMap item;
        item.insert(QStringLiteral("id"), guidText);
        item.insert(QStringLiteral("name"), adapter->FriendlyName ? QString::fromWCharArray(adapter->FriendlyName) : QStringLiteral("Adaptador de rede"));
        item.insert(QStringLiteral("description"), adapter->Description ? QString::fromWCharArray(adapter->Description) : QString());
        item.insert(QStringLiteral("type"), adapterTypeName(adapter->IfType));
        item.insert(QStringLiteral("up"), adapter->OperStatus == IfOperStatusUp);
        item.insert(QStringLiteral("status"), adapter->OperStatus == IfOperStatusUp ? QStringLiteral("Ligado") : QStringLiteral("Desligado"));
        item.insert(QStringLiteral("speedMbps"), static_cast<qulonglong>(adapter->TransmitLinkSpeed / 1000000ull));
        item.insert(QStringLiteral("mac"), QByteArray(reinterpret_cast<const char *>(adapter->PhysicalAddress),
                                                        static_cast<qsizetype>(adapter->PhysicalAddressLength)).toHex(':').toUpper());

        QStringList ipv4;
        QStringList ipv6;
        for (auto *address = adapter->FirstUnicastAddress; address; address = address->Next) {
            const QString text = addressToString(address->Address.lpSockaddr);
            if (address->Address.lpSockaddr && address->Address.lpSockaddr->sa_family == AF_INET)
                ipv4.push_back(text);
            else if (address->Address.lpSockaddr && address->Address.lpSockaddr->sa_family == AF_INET6)
                ipv6.push_back(text);
        }
        QStringList gateways;
        for (auto *gateway = adapter->FirstGatewayAddress; gateway; gateway = gateway->Next) {
            const QString text = addressToString(gateway->Address.lpSockaddr);
            if (!text.isEmpty()) gateways.push_back(text);
        }
        QStringList dns;
        for (auto *server = adapter->FirstDnsServerAddress; server; server = server->Next) {
            const QString text = addressToString(server->Address.lpSockaddr);
            if (!text.isEmpty() && !dns.contains(text)) dns.push_back(text);
        }
        item.insert(QStringLiteral("ipv4"), ipv4.join(QStringLiteral(", ")));
        item.insert(QStringLiteral("ipv6"), ipv6.join(QStringLiteral(", ")));
        item.insert(QStringLiteral("gateway"), gateways.join(QStringLiteral(", ")));
        item.insert(QStringLiteral("dns"), dns.join(QStringLiteral(", ")));
        item.insert(QStringLiteral("supportsDns"), hasGuid);
        bool supportsDoh = false;
        if (hasGuid && adapter->OperStatus == IfOperStatusUp) {
            DnsStackSnapshot probe;
            QString probeError;
            supportsDoh = captureDnsStack(interfaceDnsApi, guid, probe, probeError) && probe.version3;
        }
        item.insert(QStringLiteral("supportsDoh"), supportsDoh);
        item.insert(QStringLiteral("advancedProperties"), readAdapterAdvancedProperties(guidText));

        const QJsonObject adapterSnapshot = m_state.value(QStringLiteral("adapterSnapshots")).toObject()
                                                .value(guidText).toObject();
        const QJsonObject values = adapterSnapshot.value(QStringLiteral("values")).toObject();
        const bool savedNagle = adapterSnapshot.value(QStringLiteral("nagle")).toBool(false);
        DWORD ackFrequency = 0;
        DWORD noDelay = 0;
        const QString tcpPath = QStringLiteral("SYSTEM\\CurrentControlSet\\Services\\Tcpip\\Parameters\\Interfaces\\{%1}").arg(guidText);
        const bool hasAck = readRegistryDword(tcpPath, QStringLiteral("TcpAckFrequency"), ackFrequency);
        const bool hasNoDelay = readRegistryDword(tcpPath, QStringLiteral("TCPNoDelay"), noDelay);
        item.insert(QStringLiteral("nagleOptimized"), hasAck && ackFrequency == 1 && hasNoDelay && noDelay == 1);
        item.insert(QStringLiteral("nagleChanged"), !values.isEmpty() && savedNagle);
        list.push_back(item);
    }
#else
    Q_UNUSED(list)
#endif
    m_adapters = list;
    emit adaptersChanged();
}

void NetworkManager::refreshTcpSettings()
{
    QVariantList list;
#ifdef _WIN32
    ComScope com;
    ComPtr<IWbemServices> services;
    QString error;
    if (connectStandardCimv2(com, services, error)) {
        BSTR language = SysAllocString(L"WQL");
        BSTR query = SysAllocString(L"SELECT * FROM MSFT_NetTCPSetting");
        if (language && query) {
            ComPtr<IEnumWbemClassObject> enumerator;
            HRESULT hr = services.get()->ExecQuery(language, query,
                WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY, nullptr, enumerator.put());
            if (SUCCEEDED(hr)) {
                for (;;) {
                    ComPtr<IWbemClassObject> object;
                    ULONG returned = 0;
                    hr = enumerator.get()->Next(2000, 1, object.put(), &returned);
                    if (FAILED(hr) || returned == 0) break;
                    VARIANT name;
                    VariantInit(&name);
                    if (SUCCEEDED(object.get()->Get(L"SettingName", 0, &name, nullptr, nullptr)) && name.vt == VT_BSTR) {
                        const QString settingName = QString::fromWCharArray(name.bstrVal);
                        int autotuning = -1, effective = -1, ecn = -1, timestamps = -1;
                        getByteProperty(object.get(), L"AutoTuningLevelLocal", autotuning);
                        getByteProperty(object.get(), L"AutoTuningLevelEffective", effective);
                        getByteProperty(object.get(), L"EcnCapability", ecn);
                        getByteProperty(object.get(), L"Timestamps", timestamps);
                        QVariantMap item;
                        item.insert(QStringLiteral("name"), settingName);
                        item.insert(QStringLiteral("managed"), vytrix::network::isManagedTcpSetting(settingName.toStdString()));
                        item.insert(QStringLiteral("autotuning"), autotuning);
                        item.insert(QStringLiteral("effectiveSource"),
                            effective == 0 ? QStringLiteral("Local") :
                            effective == 1 ? QStringLiteral("Política de grupo") : QStringLiteral("Desconhecida"));
                        item.insert(QStringLiteral("ecn"), ecn);
                        item.insert(QStringLiteral("timestamps"), timestamps);
                        item.insert(QStringLiteral("changed"), m_state.value(QStringLiteral("tcpSnapshots")).toObject().contains(settingName));
                        list.push_back(item);
                    }
                    VariantClear(&name);
                }
            } else {
                error = formatHresult(hr);
            }
        }
        if (language) SysFreeString(language);
        if (query) SysFreeString(query);
    }
    if (!error.isEmpty())
        setStatus(QStringLiteral("TCP/WMI: %1").arg(error));
#endif
    m_tcpSettings = list;
    emit tcpSettingsChanged();
}

bool NetworkManager::applyDnsPreset(const QString &adapterId, const QString &presetId, bool enableDoh)
{
    if (!ensureStateReady(QStringLiteral("DNS"))) return false;
    if (!isAdmin()) {
        emit operationFinished(false, QStringLiteral("DNS"), QStringLiteral("É necessário reiniciar o VYTRIX como administrador para alterar o DNS."));
        return false;
    }
    const QByteArray presetBytes = presetId.toLatin1();
    const auto *preset = vytrix::network::findDnsPreset(std::string_view(presetBytes.constData(),
        static_cast<std::size_t>(presetBytes.size())));
    if (!preset) {
        emit operationFinished(false, QStringLiteral("DNS"), QStringLiteral("Fornecedor DNS não permitido."));
        return false;
    }
    GUID guid{};
    if (!stringToGuid(adapterId, guid)) {
        emit operationFinished(false, QStringLiteral("DNS"), QStringLiteral("Adaptador inválido."));
        return false;
    }
    bool adapterKnown = false;
    for (const QVariant &entry : m_adapters) {
        const QVariantMap map = entry.toMap();
        if (map.value(QStringLiteral("id")).toString().compare(adapterId, Qt::CaseInsensitive) == 0 &&
            map.value(QStringLiteral("up")).toBool()) {
            adapterKnown = true;
            break;
        }
    }
    if (!adapterKnown) {
        emit operationFinished(false, QStringLiteral("DNS"), QStringLiteral("Escolhe um adaptador ligado e presente na lista atual."));
        return false;
    }
#ifdef _WIN32
    DnsApi api = dnsApi();
    QJsonObject dnsSnapshots = m_state.value(QStringLiteral("dnsSnapshots")).toObject();
    const bool hadSnapshot = dnsSnapshots.contains(adapterId);
    if (hadSnapshot && !validDnsSnapshot(dnsSnapshots.value(adapterId).toObject())) {
        emit operationFinished(false, QStringLiteral("DNS"), QStringLiteral("O snapshot DNS deste adaptador está inválido. Nada foi alterado; preserva o ficheiro para análise."));
        return false;
    }
    if (enableDoh) {
        DnsStackSnapshot dohProbe;
        QString dohError;
        if (!captureDnsStack(api, guid, dohProbe, dohError) || !dohProbe.version3) {
            emit operationFinished(false, QStringLiteral("DNS over HTTPS"),
                dohError.isEmpty()
                    ? QStringLiteral("Este Windows não suporta a configuração DoH por interface necessária. O DNS não foi alterado.")
                    : QStringLiteral("Não foi possível confirmar o suporte DoH: %1. O DNS não foi alterado.").arg(dohError));
            return false;
        }
    }
    if (!hadSnapshot) {
        DnsStackSnapshot v4;
        QString error;
        if (!captureDnsStack(api, guid, v4, error)) {
            emit operationFinished(false, QStringLiteral("DNS"), QStringLiteral("Não foi possível ler o DNS IPv4 original; nada foi alterado: %1").arg(error));
            return false;
        }
        QJsonObject snapshot;
        QJsonObject ipv4;
        ipv4.insert(QStringLiteral("nameServer"), v4.nameServer);
        QJsonArray properties;
        for (const QVariant &entry : v4.dohProperties)
            properties.append(QJsonObject::fromVariantMap(entry.toMap()));
        ipv4.insert(QStringLiteral("dohProperties"), properties);
        ipv4.insert(QStringLiteral("version3"), v4.version3);
        snapshot.insert(QStringLiteral("ipv4"), ipv4);
        snapshot.insert(QStringLiteral("capturedAt"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
        if (!validDnsSnapshot(snapshot)) {
            emit operationFinished(false, QStringLiteral("DNS"),
                QStringLiteral("O estado DNS original contém propriedades que o VYTRIX não consegue preservar com segurança. Nada foi alterado."));
            return false;
        }
        dnsSnapshots.insert(adapterId, snapshot);
        m_state.insert(QStringLiteral("dnsSnapshots"), dnsSnapshots);
        QString saveError;
        if (!saveState(&saveError)) {
            dnsSnapshots.remove(adapterId);
            m_state.insert(QStringLiteral("dnsSnapshots"), dnsSnapshots);
            emit operationFinished(false, QStringLiteral("DNS"), QStringLiteral("Não foi possível guardar o DNS original: %1").arg(saveError));
            return false;
        }
    }

    const QString v4Servers = QString::fromUtf8(preset->ipv4Primary.data(), static_cast<qsizetype>(preset->ipv4Primary.size())) +
                              QStringLiteral(", ") + QString::fromUtf8(preset->ipv4Secondary.data(), static_cast<qsizetype>(preset->ipv4Secondary.size()));
    const QString templateUri = enableDoh
        ? QString::fromUtf8(preset->dohTemplate.data(), static_cast<qsizetype>(preset->dohTemplate.size()))
        : QString();
    QString error;
    const bool applied = setDnsStack(api, guid, v4Servers, templateUri, error);
    const bool verified = applied && verifyDnsStack(api, guid, v4Servers, templateUri, error);
    if (!verified) {
        const QJsonObject snapshot = m_state.value(QStringLiteral("dnsSnapshots")).toObject().value(adapterId).toObject();
        QString rollback4;
        const bool rolled4 = restoreDnsStack(api, guid, snapshot.value(QStringLiteral("ipv4")).toObject(), rollback4);
        QString stateRollbackMessage;
        if (rolled4 && !hadSnapshot) {
            dnsSnapshots.remove(adapterId);
            m_state.insert(QStringLiteral("dnsSnapshots"), dnsSnapshots);
            QString stateError;
            if (!saveState(&stateError)) {
                dnsSnapshots.insert(adapterId, snapshot);
                m_state.insert(QStringLiteral("dnsSnapshots"), dnsSnapshots);
                stateRollbackMessage = QStringLiteral(" O DNS foi reposto, mas a atualização do estado local falhou: %1").arg(stateError);
            }
        }
        const QString rollback = !rolled4
            ? QStringLiteral(" A reposição automática também falhou: %1").arg(rollback4)
            : stateRollbackMessage;
        emit operationFinished(false, QStringLiteral("DNS"), QStringLiteral("O Windows recusou a configuração: %1.%2").arg(error, rollback));
        refreshAdapters();
        return false;
    }
    refreshAdapters();
    const QString dohLabel = enableDoh ? QStringLiteral("com DNS over HTTPS") : QStringLiteral("sem DoH");
    emit operationFinished(true, QStringLiteral("DNS aplicado"),
        QStringLiteral("%1 foi aplicado ao adaptador selecionado (%2). O DNS anterior ficou guardado para restauro.")
            .arg(QString::fromUtf8(preset->name.data(), static_cast<qsizetype>(preset->name.size())), dohLabel));
    setStatus(QStringLiteral("DNS alterado em %1").arg(adapterId));
    return true;
#else
    Q_UNUSED(enableDoh)
    emit operationFinished(false, QStringLiteral("DNS"), QStringLiteral("A alteração de DNS só está disponível no Windows."));
    return false;
#endif
}


bool NetworkManager::hasDnsSnapshot(const QString &adapterId) const
{
    return m_state.value(QStringLiteral("dnsSnapshots")).toObject().contains(adapterId);
}

bool NetworkManager::restoreDns(const QString &adapterId)
{
    if (!ensureStateReady(QStringLiteral("Restauro DNS"))) return false;
    if (!isAdmin()) {
        emit operationFinished(false, QStringLiteral("Restauro DNS"), QStringLiteral("É necessário reiniciar o VYTRIX como administrador."));
        return false;
    }
    GUID guid{};
    if (!stringToGuid(adapterId, guid)) {
        emit operationFinished(false, QStringLiteral("Restauro DNS"), QStringLiteral("Identificador do adaptador inválido."));
        return false;
    }
    QJsonObject dnsSnapshots = m_state.value(QStringLiteral("dnsSnapshots")).toObject();
    if (!dnsSnapshots.contains(adapterId)) {
        emit operationFinished(false, QStringLiteral("Restauro DNS"), QStringLiteral("Não existe um snapshot DNS para este adaptador."));
        return false;
    }
#ifdef _WIN32
    const QJsonObject snapshot = dnsSnapshots.value(adapterId).toObject();
    if (!validDnsSnapshot(snapshot)) {
        emit operationFinished(false, QStringLiteral("Restauro DNS"), QStringLiteral("O snapshot DNS está inválido. Foi mantido intacto e não será aplicado."));
        return false;
    }
    DnsApi api = dnsApi();
    QString error4;
    const bool ok4 = restoreDnsStack(api, guid, snapshot.value(QStringLiteral("ipv4")).toObject(), error4);
    if (!ok4) {
        emit operationFinished(false, QStringLiteral("Restauro DNS"), QStringLiteral("O DNS IPv4 original não foi totalmente reposto. O snapshot foi mantido. %1").arg(error4));
        return false;
    }
    dnsSnapshots.remove(adapterId);
    m_state.insert(QStringLiteral("dnsSnapshots"), dnsSnapshots);
    QString saveError;
    if (!saveState(&saveError)) {
        // Os valores foram restaurados, mas manter o snapshot evita perder o histórico.
        dnsSnapshots.insert(adapterId, snapshot);
        m_state.insert(QStringLiteral("dnsSnapshots"), dnsSnapshots);
        emit operationFinished(false, QStringLiteral("Restauro DNS"), QStringLiteral("DNS restaurado, mas não foi possível actualizar o estado local: %1").arg(saveError));
        return false;
    }
    refreshAdapters();
    emit operationFinished(true, QStringLiteral("DNS restaurado"), QStringLiteral("As definições DNS originais do adaptador foram repostas."));
    return true;
#else
    emit operationFinished(false, QStringLiteral("Restauro DNS"), QStringLiteral("O restauro DNS só está disponível no Windows."));
    return false;
#endif
}

void NetworkManager::benchmarkDns(const QString &resolverAddress, const QString &adapterId)
{
    if (m_dnsWatcher.isRunning() || m_busy) {
        emit operationFinished(false, QStringLiteral("Benchmark DNS"), QStringLiteral("Já existe uma análise em execução."));
        return;
    }
    const QHostAddress resolver(resolverAddress);
    if (resolver.protocol() != QAbstractSocket::IPv4Protocol) {
        emit operationFinished(false, QStringLiteral("Benchmark DNS"), QStringLiteral("Indica um endereço IPv4 de DNS válido."));
        return;
    }
    QString sourceAddress;
    bool adapterFound = false;
    for (const QVariant &entry : m_adapters) {
        const QVariantMap adapter = entry.toMap();
        if (adapter.value(QStringLiteral("id")).toString().compare(adapterId, Qt::CaseInsensitive) != 0)
            continue;
        adapterFound = true;
        if (!adapter.value(QStringLiteral("up")).toBool()) break;
        const QStringList addresses = adapter.value(QStringLiteral("ipv4")).toString()
                                          .split(QStringLiteral(", "), Qt::SkipEmptyParts);
        for (const QString &candidate : addresses) {
            const QHostAddress address(candidate);
            if (address.protocol() == QAbstractSocket::IPv4Protocol && !address.isNull() &&
                address != QHostAddress::AnyIPv4 && !address.isLoopback() &&
                !address.isLinkLocal() && !address.isMulticast() && !address.isBroadcast()) {
                sourceAddress = candidate;
                break;
            }
        }
        break;
    }
    if (!adapterFound || sourceAddress.isEmpty()) {
        emit operationFinished(false, QStringLiteral("Benchmark DNS"),
            QStringLiteral("O adaptador seleccionado não está disponível ou não tem um endereço IPv4 utilizável."));
        return;
    }
    setBusy(true);
    setStatus(QStringLiteral("A testar 20 consultas DNS em %1 através de %2…").arg(resolverAddress, sourceAddress));
    m_dnsWatcher.setFuture(QtConcurrent::run([resolverAddress, sourceAddress] {
        return benchmarkDnsServer(resolverAddress, sourceAddress);
    }));
}

void NetworkManager::startMonitor(const QString &target)
{
    const QString cleanTarget = target.trimmed();
    if (cleanTarget.isEmpty()) {
        emit operationFinished(false, QStringLiteral("Monitor de rede"), QStringLiteral("Indica um endereço IP ou nome de domínio."));
        return;
    }
    if (m_monitoring) stopMonitor();
    m_monitorTarget = cleanTarget;
    m_pingHistory.clear();
    m_pingAverage = 0.0;
    m_pingJitter = 0.0;
    m_packetLoss = 0.0;
    m_monitoring = true;
    emit monitorChanged();
    setStatus(QStringLiteral("Monitor ativo: %1").arg(cleanTarget));
    queuePingSample();
    m_monitorTimer.start();
}

void NetworkManager::stopMonitor()
{
    m_monitorTimer.stop();
    m_monitoring = false;
    emit monitorChanged();
    setStatus(QStringLiteral("Monitor parado"));
}

void NetworkManager::queuePingSample()
{
    if (!m_monitoring || m_pingWatcher.isRunning()) return;
    const QString target = m_monitorTarget;
    m_pingWatcher.setFuture(QtConcurrent::run([target] { return pingOnce(target, 900); }));
}

void NetworkManager::appendPingSample(const QVariantMap &sample)
{
    if (!m_monitoring || sample.value(QStringLiteral("target")).toString() != m_monitorTarget)
        return;
    QVariantMap entry = sample;
    entry.insert(QStringLiteral("success"), sample.value(QStringLiteral("success")).toBool());
    if (m_pingHistory.size() >= 60) m_pingHistory.removeFirst();
    m_pingHistory.push_back(entry);
    updateMonitorMetrics();
    emit monitorChanged();
}

void NetworkManager::updateMonitorMetrics()
{
    QList<double> values;
    int failed = 0;
    for (const QVariant &value : m_pingHistory) {
        const QVariantMap sample = value.toMap();
        if (sample.value(QStringLiteral("success")).toBool())
            values.push_back(sample.value(QStringLiteral("latency")).toDouble());
        else
            ++failed;
    }
    m_packetLoss = m_pingHistory.isEmpty() ? 0.0 : 100.0 * failed / m_pingHistory.size();
    if (values.isEmpty()) {
        m_pingAverage = 0.0;
        m_pingJitter = 0.0;
        return;
    }
    double sum = 0.0;
    for (double value : values) sum += value;
    m_pingAverage = sum / values.size();
    if (values.size() < 2) {
        m_pingJitter = 0.0;
        return;
    }
    double differenceSum = 0.0;
    for (qsizetype i = 1; i < values.size(); ++i)
        differenceSum += std::abs(values[i] - values[i - 1]);
    m_pingJitter = differenceSum / (values.size() - 1);
}

bool NetworkManager::setNagleOptimization(const QString &adapterId, bool enabled)
{
    if (!ensureStateReady(QStringLiteral("TCP por adaptador"))) return false;
    if (!isAdmin()) {
        emit operationFinished(false, QStringLiteral("TCP por adaptador"), QStringLiteral("É necessário reiniciar o VYTRIX como administrador."));
        return false;
    }
    GUID guid{};
    if (!stringToGuid(adapterId, guid)) {
        emit operationFinished(false, QStringLiteral("TCP por adaptador"), QStringLiteral("Identificador do adaptador inválido."));
        return false;
    }
    bool known = false;
    for (const QVariant &entry : m_adapters)
        if (entry.toMap().value(QStringLiteral("id")).toString().compare(adapterId, Qt::CaseInsensitive) == 0)
            known = true;
    if (!known) {
        emit operationFinished(false, QStringLiteral("TCP por adaptador"), QStringLiteral("O adaptador já não está presente."));
        return false;
    }
#ifdef _WIN32
    const QString path = QStringLiteral("SYSTEM\\CurrentControlSet\\Services\\Tcpip\\Parameters\\Interfaces\\{%1}").arg(adapterId);
    const QStringList names{QStringLiteral("TcpAckFrequency"), QStringLiteral("TCPNoDelay")};
    QJsonObject snapshots = m_state.value(QStringLiteral("adapterSnapshots")).toObject();
    QJsonObject snapshot = snapshots.value(adapterId).toObject();
    QJsonObject values = snapshot.value(QStringLiteral("values")).toObject();
    const bool hadSnapshot = snapshots.contains(adapterId);
    if (hadSnapshot && !validAdapterRegistrySnapshot(snapshot)) {
        emit operationFinished(false, QStringLiteral("TCP por adaptador"),
            QStringLiteral("O snapshot deste adaptador está inválido. Nada foi alterado; preserva o ficheiro para análise."));
        return false;
    }
    if (!enabled && values.isEmpty()) {
        emit operationFinished(false, QStringLiteral("TCP por adaptador"), QStringLiteral("Não existe snapshot para este adaptador; o VYTRIX não vai apagar valores que não guardou."));
        return false;
    }
    if (enabled && !hadSnapshot) {
        for (const QString &name : names) {
            RegistryValueSnapshot original;
            QString readError;
            if (!readRegistryValue(path, name, original, readError)) {
                emit operationFinished(false, QStringLiteral("TCP por adaptador"),
                    QStringLiteral("Não foi possível ler o valor original %1: %2. Nada foi alterado.").arg(name, readError));
                return false;
            }
            QJsonObject item;
            item.insert(QStringLiteral("exists"), original.exists);
            item.insert(QStringLiteral("type"), static_cast<int>(original.type));
            item.insert(QStringLiteral("data"), QString::fromLatin1(original.data.toBase64()));
            values.insert(name, item);
        }
        snapshot.insert(QStringLiteral("values"), values);
        snapshot.insert(QStringLiteral("nagle"), true);
        snapshot.insert(QStringLiteral("capturedAt"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
        snapshots.insert(adapterId, snapshot);
        m_state.insert(QStringLiteral("adapterSnapshots"), snapshots);
        QString saveError;
        if (!saveState(&saveError)) {
            snapshots.remove(adapterId);
            m_state.insert(QStringLiteral("adapterSnapshots"), snapshots);
            emit operationFinished(false, QStringLiteral("TCP por adaptador"), QStringLiteral("Não foi possível guardar o estado original: %1").arg(saveError));
            return false;
        }
    }
    QString error;
    bool ok = true;
    auto restoreOriginalValues = [&](QString &restoreError) {
        bool restored = true;
        for (const QString &name : names) {
            const QJsonObject item = values.value(name).toObject();
            RegistryValueSnapshot original;
            original.exists = item.value(QStringLiteral("exists")).toBool();
            original.type = static_cast<DWORD>(item.value(QStringLiteral("type")).toInt());
            original.data = QByteArray::fromBase64(item.value(QStringLiteral("data")).toString().toLatin1());
            QString itemError;
            if (!restoreRegistryValue(path, name, original, itemError)) {
                restored = false;
            } else {
                RegistryValueSnapshot readBack;
                QString verifyError;
                if (!readRegistryValue(path, name, readBack, verifyError) ||
                    readBack.exists != original.exists ||
                    (original.exists && (readBack.type != original.type || readBack.data != original.data))) {
                    itemError = verifyError.isEmpty() ? QStringLiteral("a leitura de confirmação diverge do snapshot") : verifyError;
                    restored = false;
                }
            }
            if (!itemError.isEmpty()) {
                if (!restoreError.isEmpty()) restoreError += QStringLiteral("; ");
                restoreError += name + QStringLiteral(": ") + itemError;
            }
        }
        return restored;
    };
    if (enabled) {
        ok = writeRegistryDword(path, QStringLiteral("TcpAckFrequency"), 1, error) &&
             writeRegistryDword(path, QStringLiteral("TCPNoDelay"), 1, error);
    } else {
        ok = restoreOriginalValues(error);
    }
    if (ok && enabled) {
        DWORD ack = 0, noDelay = 0;
        ok = readRegistryDword(path, QStringLiteral("TcpAckFrequency"), ack) && ack == 1 &&
             readRegistryDword(path, QStringLiteral("TCPNoDelay"), noDelay) && noDelay == 1;
        if (!ok) error = QStringLiteral("O Windows não confirmou os dois valores TCP.");
    }
    if (!ok) {
        if (enabled) {
            QString rollbackError;
            const bool rolledBack = restoreOriginalValues(rollbackError);
            if (rolledBack && !hadSnapshot) {
                snapshots.remove(adapterId);
                m_state.insert(QStringLiteral("adapterSnapshots"), snapshots);
                QString stateError;
                if (!saveState(&stateError)) {
                    snapshots.insert(adapterId, snapshot);
                    m_state.insert(QStringLiteral("adapterSnapshots"), snapshots);
                    error += QStringLiteral(" O restauro foi aplicado, mas o snapshot não pôde ser removido: %1").arg(stateError);
                }
            } else if (!rolledBack) {
                error += QStringLiteral(" O restauro automático também falhou; o snapshot foi mantido: %1").arg(rollbackError);
            }
        }
        emit operationFinished(false, QStringLiteral("TCP por adaptador"), error);
        refreshAdapters();
        return false;
    }
    if (!enabled) {
        snapshots.remove(adapterId);
        m_state.insert(QStringLiteral("adapterSnapshots"), snapshots);
        QString saveError;
        if (!saveState(&saveError)) {
            snapshots.insert(adapterId, snapshot);
            m_state.insert(QStringLiteral("adapterSnapshots"), snapshots);
            emit operationFinished(false, QStringLiteral("TCP por adaptador"), QStringLiteral("Valores restaurados, mas o estado local não foi actualizado: %1").arg(saveError));
            return false;
        }
    }
    refreshAdapters();
    emit operationFinished(true, QStringLiteral("TCP por adaptador"), enabled
        ? QStringLiteral("Nagle/ACK foi configurado neste adaptador. O efeito depende do tráfego e do driver; mede antes/depois e restaura se não ajudar.")
        : QStringLiteral("Os valores TCP originais deste adaptador foram restaurados."));
    return true;
#else
    Q_UNUSED(enabled)
    emit operationFinished(false, QStringLiteral("TCP por adaptador"), QStringLiteral("A operação só está disponível no Windows."));
    return false;
#endif
}

bool NetworkManager::restoreAdapterSettings(const QString &adapterId)
{
    return setNagleOptimization(adapterId, false);
}


bool NetworkManager::hasAdapterSnapshot(const QString &adapterId) const
{
#ifdef _WIN32
    const QJsonObject snapshot = m_state.value(QStringLiteral("adapterSnapshots")).toObject().value(adapterId).toObject();
    return validAdapterRegistrySnapshot(snapshot);
#else
    Q_UNUSED(adapterId)
    return false;
#endif
}

bool NetworkManager::setTcpAutotuningNormal(const QString &settingName)
{
    if (!ensureStateReady(QStringLiteral("TCP global"))) return false;
    if (!isAdmin()) {
        emit operationFinished(false, QStringLiteral("TCP global"), QStringLiteral("É necessário reiniciar o VYTRIX como administrador."));
        return false;
    }
    const QByteArray nameBytes = settingName.toLatin1();
    if (!vytrix::network::isManagedTcpSetting(std::string_view(nameBytes.constData(), static_cast<std::size_t>(nameBytes.size())))) {
        emit operationFinished(false, QStringLiteral("TCP global"), QStringLiteral("O perfil TCP não pertence à lista permitida."));
        return false;
    }
#ifdef _WIN32
    // Captura o valor original antes de alterar o perfil WMI.
    ComScope com;
    ComPtr<IWbemServices> services;
    QString error;
    if (!connectStandardCimv2(com, services, error)) {
        emit operationFinished(false, QStringLiteral("TCP global"), error);
        return false;
    }
    const QString query = QStringLiteral("SELECT * FROM MSFT_NetTCPSetting WHERE SettingName='%1'").arg(settingName);
    BSTR language = SysAllocString(L"WQL");
    BSTR queryText = SysAllocString(reinterpret_cast<const OLECHAR *>(query.utf16()));
    ComPtr<IEnumWbemClassObject> enumerator;
    HRESULT hr = services.get()->ExecQuery(language, queryText,
        WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY, nullptr, enumerator.put());
    if (language) SysFreeString(language);
    if (queryText) SysFreeString(queryText);
    if (FAILED(hr)) {
        emit operationFinished(false, QStringLiteral("TCP global"), formatHresult(hr));
        return false;
    }
    ComPtr<IWbemClassObject> object;
    ULONG returned = 0;
    hr = enumerator.get()->Next(5000, 1, object.put(), &returned);
    int originalValue = -1;
    int effectiveSource = -1;
    if (FAILED(hr) || returned == 0 ||
        !getByteProperty(object.get(), L"AutoTuningLevelLocal", originalValue) ||
        !getByteProperty(object.get(), L"AutoTuningLevelEffective", effectiveSource)) {
        emit operationFinished(false, QStringLiteral("TCP global"), QStringLiteral("Não foi possível ler o estado TCP local e efetivo do perfil."));
        return false;
    }
    if (effectiveSource != 0) {
        emit operationFinished(false, QStringLiteral("TCP global"),
            effectiveSource == 1
                ? QStringLiteral("O autotuning deste perfil é controlado por Política de Grupo e não será alterado.")
                : QStringLiteral("A origem efetiva do autotuning é desconhecida; a alteração foi bloqueada."));
        return false;
    }
    if (originalValue == 3) {
        emit operationFinished(true, QStringLiteral("TCP global"), QStringLiteral("O perfil %1 já utiliza autotuning Normal; não foi alterado.").arg(settingName));
        return true;
    }
    QJsonObject snapshots = m_state.value(QStringLiteral("tcpSnapshots")).toObject();
    const bool hadSnapshot = snapshots.contains(settingName);
    if (hadSnapshot && !validTcpSnapshot(snapshots.value(settingName).toObject())) {
        emit operationFinished(false, QStringLiteral("TCP global"),
            QStringLiteral("O snapshot deste perfil TCP está inválido. Nada foi alterado."));
        return false;
    }
    if (!hadSnapshot) {
        QJsonObject snapshot;
        snapshot.insert(QStringLiteral("autotuning"), originalValue);
        snapshot.insert(QStringLiteral("capturedAt"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
        snapshots.insert(settingName, snapshot);
        m_state.insert(QStringLiteral("tcpSnapshots"), snapshots);
        QString saveError;
        if (!saveState(&saveError)) {
            snapshots.remove(settingName);
            m_state.insert(QStringLiteral("tcpSnapshots"), snapshots);
            emit operationFinished(false, QStringLiteral("TCP global"), QStringLiteral("Não foi possível guardar o valor original: %1").arg(saveError));
            return false;
        }
    }
    if (!updateTcpAutotuningWmi(settingName, 3, error)) {
        QString rollbackError;
        const bool rolledBack = updateTcpAutotuningWmi(settingName, originalValue, rollbackError);
        if (rolledBack && !hadSnapshot) {
            const QJsonObject savedSnapshot = snapshots.value(settingName).toObject();
            snapshots.remove(settingName);
            m_state.insert(QStringLiteral("tcpSnapshots"), snapshots);
            QString stateError;
            if (!saveState(&stateError)) {
                snapshots.insert(settingName, savedSnapshot);
                m_state.insert(QStringLiteral("tcpSnapshots"), snapshots);
                error += QStringLiteral(" O valor original foi reposto, mas não foi possível remover o snapshot: %1").arg(stateError);
            }
        } else if (!rolledBack) {
            error += QStringLiteral(" A reposição automática não foi confirmada; o snapshot foi mantido para restauro manual: %1").arg(rollbackError);
        }
        emit operationFinished(false, QStringLiteral("TCP global"), error);
        refreshTcpSettings();
        return false;
    }
    refreshTcpSettings();
    emit operationFinished(true, QStringLiteral("TCP global"), QStringLiteral("Autotuning Normal aplicado ao perfil %1 e confirmado por WMI. Não altera todos os adaptadores nem garante menor ping.").arg(settingName));
    return true;
#else
    emit operationFinished(false, QStringLiteral("TCP global"), QStringLiteral("WMI TCP só está disponível no Windows."));
    return false;
#endif
}

bool NetworkManager::restoreTcpSettings(const QString &settingName)
{
    if (!ensureStateReady(QStringLiteral("Restauro TCP"))) return false;
    if (!isAdmin()) {
        emit operationFinished(false, QStringLiteral("Restauro TCP"), QStringLiteral("É necessário reiniciar o VYTRIX como administrador."));
        return false;
    }
    const QByteArray nameBytes = settingName.toLatin1();
    if (!vytrix::network::isManagedTcpSetting(std::string_view(nameBytes.constData(), static_cast<std::size_t>(nameBytes.size())))) {
        emit operationFinished(false, QStringLiteral("Restauro TCP"), QStringLiteral("O perfil TCP não pertence à lista permitida."));
        return false;
    }
    QJsonObject snapshots = m_state.value(QStringLiteral("tcpSnapshots")).toObject();
    if (!snapshots.contains(settingName)) {
        emit operationFinished(false, QStringLiteral("Restauro TCP"), QStringLiteral("Não existe snapshot deste perfil."));
        return false;
    }
#ifdef _WIN32
    const QJsonObject savedSnapshot = snapshots.value(settingName).toObject();
    const int original = savedSnapshot.value(QStringLiteral("autotuning")).toInt(-1);
    if (!validTcpSnapshot(savedSnapshot) || original < 0 || original > 4) {
        emit operationFinished(false, QStringLiteral("Restauro TCP"), QStringLiteral("O valor original guardado é inválido. O snapshot foi mantido."));
        return false;
    }
    QString error;
    if (!updateTcpAutotuningWmi(settingName, original, error)) {
        emit operationFinished(false, QStringLiteral("Restauro TCP"), QStringLiteral("Não foi possível restaurar o valor original: %1").arg(error));
        return false;
    }
    snapshots.remove(settingName);
    m_state.insert(QStringLiteral("tcpSnapshots"), snapshots);
    QString saveError;
    if (!saveState(&saveError)) {
        snapshots.insert(settingName, savedSnapshot);
        m_state.insert(QStringLiteral("tcpSnapshots"), snapshots);
        emit operationFinished(false, QStringLiteral("Restauro TCP"), QStringLiteral("Valor restaurado, mas o snapshot não pôde ser removido: %1").arg(saveError));
        return false;
    }
    refreshTcpSettings();
    emit operationFinished(true, QStringLiteral("Restauro TCP"), QStringLiteral("O valor original do perfil %1 foi restaurado.").arg(settingName));
    return true;
#else
    emit operationFinished(false, QStringLiteral("Restauro TCP"), QStringLiteral("Restauro WMI só está disponível no Windows."));
    return false;
#endif
}


bool NetworkManager::restoreAllManagedChanges(QString *error)
{
    if (!m_stateReady) { if (error) *error = m_stateError; return false; }
    const QJsonObject dns = m_state.value(QStringLiteral("dnsSnapshots")).toObject();
    const QJsonObject adapters = m_state.value(QStringLiteral("adapterSnapshots")).toObject();
    const QJsonObject tcp = m_state.value(QStringLiteral("tcpSnapshots")).toObject();
    const QJsonObject qos = m_state.value(QStringLiteral("qosSnapshots")).toObject();
    if (dns.isEmpty() && adapters.isEmpty() && tcp.isEmpty() && qos.isEmpty()) return true;
    if (!isAdmin()) { if (error) *error = QStringLiteral("É necessário executar a preparação de desinstalação com permissões de administrador para restaurar a rede."); return false; }
    QStringList failures;
    for (const QString &id : dns.keys()) {
        if (!restoreDns(id)) failures << QStringLiteral("DNS %1: restauro falhou").arg(id);
    }
    for (const QString &id : adapters.keys()) {
        if (!restoreAdapterSettings(id)) failures << QStringLiteral("Adaptador %1: restauro falhou").arg(id);
    }
    for (const QString &name : tcp.keys()) {
        if (!restoreTcpSettings(name)) failures << QStringLiteral("TCP %1: restauro falhou").arg(name);
    }
    if (!qos.isEmpty() && !restoreGameTrafficPriority())
        failures << QStringLiteral("Prioridade de jogo: restauro falhou");
    if (!failures.isEmpty()) { if (error) *error = failures.join(QStringLiteral("\n")); return false; }
    return true;
}

QStringList NetworkManager::desiredGameExecutables() const
{
    QStringList out;
    auto add = [&](const QString &name) {
        if (!vytrix::network::shouldPrioritizeGameProcess(name.toStdString())) return;
        for (const QString &existing : out)
            if (existing.compare(name, Qt::CaseInsensitive) == 0) return;
        out << name;
    };
    for (const auto &exe : vytrix::network::builtinGameExecutables())
        add(QString::fromStdString(exe));
    for (const QString &exe : m_gameTrafficTargets)
        add(exe);
    return out;
}

#ifdef _WIN32
namespace {

constexpr wchar_t kQosRoot[] = L"SOFTWARE\\Policies\\Microsoft\\Windows\\QoS";
constexpr wchar_t kMmProfile[] = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Multimedia\\SystemProfile";

bool writeRegSz(HKEY key, const wchar_t *name, const QString &value)
{
    const std::wstring wide = value.toStdWString();
    return RegSetValueExW(key, name, 0, REG_SZ,
                          reinterpret_cast<const BYTE *>(wide.c_str()),
                          static_cast<DWORD>((wide.size() + 1) * sizeof(wchar_t))) == ERROR_SUCCESS;
}

QJsonObject readDwordSnapshot(HKEY root, const wchar_t *path, const wchar_t *name)
{
    QJsonObject snap{{QStringLiteral("existed"), false}};
    HKEY key = nullptr;
    if (RegOpenKeyExW(root, path, 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS) return snap;
    DWORD type = 0, value = 0, size = sizeof(value);
    if (RegQueryValueExW(key, name, nullptr, &type, reinterpret_cast<LPBYTE>(&value), &size) == ERROR_SUCCESS
        && type == REG_DWORD) {
        snap.insert(QStringLiteral("existed"), true);
        snap.insert(QStringLiteral("value"), static_cast<int>(value));
    }
    RegCloseKey(key);
    return snap;
}

bool writeDword(HKEY root, const wchar_t *path, const wchar_t *name, DWORD value)
{
    HKEY key = nullptr;
    DWORD disp = 0;
    if (RegCreateKeyExW(root, path, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, &disp) != ERROR_SUCCESS)
        return false;
    const LONG r = RegSetValueExW(key, name, 0, REG_DWORD, reinterpret_cast<const BYTE *>(&value), sizeof(value));
    RegCloseKey(key);
    return r == ERROR_SUCCESS;
}

bool restoreDword(HKEY root, const wchar_t *path, const wchar_t *name, const QJsonObject &snap)
{
    HKEY key = nullptr;
    if (RegOpenKeyExW(root, path, 0, KEY_SET_VALUE, &key) != ERROR_SUCCESS)
        return !snap.value(QStringLiteral("existed")).toBool();
    bool ok = true;
    if (snap.value(QStringLiteral("existed")).toBool()) {
        const DWORD value = static_cast<DWORD>(snap.value(QStringLiteral("value")).toInt());
        ok = RegSetValueExW(key, name, 0, REG_DWORD, reinterpret_cast<const BYTE *>(&value), sizeof(value)) == ERROR_SUCCESS;
    } else {
        const LONG r = RegDeleteValueW(key, name);
        ok = r == ERROR_SUCCESS || r == ERROR_FILE_NOT_FOUND;
    }
    RegCloseKey(key);
    return ok;
}

bool writeQosPolicy(const QString &exeName)
{
    const QString policy = QString::fromStdString(vytrix::network::qosPolicyName(exeName.toStdString()));
    const QString path = QStringLiteral("SOFTWARE\\Policies\\Microsoft\\Windows\\QoS\\") + policy;
    HKEY key = nullptr;
    DWORD disp = 0;
    if (RegCreateKeyExW(HKEY_LOCAL_MACHINE, reinterpret_cast<LPCWSTR>(path.utf16()), 0, nullptr, 0,
                        KEY_SET_VALUE, nullptr, &key, &disp) != ERROR_SUCCESS)
        return false;
    const bool ok = writeRegSz(key, L"Version", QStringLiteral("1.0"))
        && writeRegSz(key, L"Application Name", exeName)
        && writeRegSz(key, L"Protocol", QStringLiteral("*"))
        && writeRegSz(key, L"Local Port", QStringLiteral("*"))
        && writeRegSz(key, L"Local IP", QStringLiteral("*"))
        && writeRegSz(key, L"Local IP Prefix Length", QStringLiteral("*"))
        && writeRegSz(key, L"Remote Port", QStringLiteral("*"))
        && writeRegSz(key, L"Remote IP", QStringLiteral("*"))
        && writeRegSz(key, L"Remote IP Prefix Length", QStringLiteral("*"))
        && writeRegSz(key, L"DSCP Value", QString::number(vytrix::network::kGameDscpEf))
        && writeRegSz(key, L"Throttle Rate", QStringLiteral("-1"));
    RegCloseKey(key);
    return ok;
}

bool deleteVytrixQosPolicies()
{
    HKEY root = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, kQosRoot, 0, KEY_READ | KEY_WRITE, &root) != ERROR_SUCCESS)
        return GetLastError() == ERROR_FILE_NOT_FOUND;
    QStringList names;
    for (DWORD i = 0;; ++i) {
        wchar_t name[256]{};
        DWORD len = static_cast<DWORD>(std::size(name));
        const LONG r = RegEnumKeyExW(root, i, name, &len, nullptr, nullptr, nullptr, nullptr);
        if (r == ERROR_NO_MORE_ITEMS) break;
        if (r != ERROR_SUCCESS) continue;
        const QString keyName = QString::fromWCharArray(name, static_cast<int>(len));
        if (keyName.startsWith(QStringLiteral("VYTRIX-Game-"))) names << keyName;
    }
    bool ok = true;
    for (const QString &name : names) {
        const LONG r = RegDeleteTreeW(root, reinterpret_cast<LPCWSTR>(name.utf16()));
        if (r != ERROR_SUCCESS && r != ERROR_FILE_NOT_FOUND) ok = false;
    }
    RegCloseKey(root);
    return ok;
}

} // namespace
#endif

bool NetworkManager::applyGameTrafficPolicies(QString *error)
{
#ifdef _WIN32
    QJsonObject snap = m_state.value(QStringLiteral("qosSnapshots")).toObject();
    if (!snap.contains(QStringLiteral("networkThrottling"))) {
        snap.insert(QStringLiteral("networkThrottling"),
                    readDwordSnapshot(HKEY_LOCAL_MACHINE, kMmProfile, L"NetworkThrottlingIndex"));
        snap.insert(QStringLiteral("systemResponsiveness"),
                    readDwordSnapshot(HKEY_LOCAL_MACHINE, kMmProfile, L"SystemResponsiveness"));
    }
    if (!deleteVytrixQosPolicies()) {
        if (error) *error = QStringLiteral("Não foi possível actualizar as políticas QoS anteriores.");
        return false;
    }
    const QStringList targets = desiredGameExecutables();
    for (const QString &exe : targets) {
        if (!writeQosPolicy(exe)) {
            if (error) *error = QStringLiteral("Não foi possível criar a política QoS para %1.").arg(exe);
            return false;
        }
    }
    // Remove o estrangulamento multimédia do Windows; não marca browsers nem streaming.
    if (!writeDword(HKEY_LOCAL_MACHINE, kMmProfile, L"NetworkThrottlingIndex", 0xFFFFFFFFu)
        || !writeDword(HKEY_LOCAL_MACHINE, kMmProfile, L"SystemResponsiveness", 0)) {
        if (error) *error = QStringLiteral("Não foi possível ajustar o perfil multimédia do Windows.");
        return false;
    }
    snap.insert(QStringLiteral("enabled"), true);
    QJsonArray applied;
    for (const QString &exe : targets) applied.append(exe);
    snap.insert(QStringLiteral("targets"), applied);
    m_state.insert(QStringLiteral("qosSnapshots"), snap);
    QString saveError;
    if (!saveState(&saveError)) {
        if (error) *error = saveError;
        return false;
    }
    m_gameTrafficTargets = targets;
    return true;
#else
    if (error) *error = QStringLiteral("A prioridade de tráfego só está disponível no Windows.");
    return false;
#endif
}

bool NetworkManager::removeGameTrafficPolicies(QString *error)
{
#ifdef _WIN32
    const QJsonObject snap = m_state.value(QStringLiteral("qosSnapshots")).toObject();
    if (!deleteVytrixQosPolicies()) {
        if (error) *error = QStringLiteral("Não foi possível remover as políticas QoS do VYTRIX.");
        return false;
    }
    if (snap.contains(QStringLiteral("networkThrottling"))
        && !restoreDword(HKEY_LOCAL_MACHINE, kMmProfile, L"NetworkThrottlingIndex",
                         snap.value(QStringLiteral("networkThrottling")).toObject())) {
        if (error) *error = QStringLiteral("Não foi possível repor NetworkThrottlingIndex.");
        return false;
    }
    if (snap.contains(QStringLiteral("systemResponsiveness"))
        && !restoreDword(HKEY_LOCAL_MACHINE, kMmProfile, L"SystemResponsiveness",
                         snap.value(QStringLiteral("systemResponsiveness")).toObject())) {
        if (error) *error = QStringLiteral("Não foi possível repor SystemResponsiveness.");
        return false;
    }
    m_state.insert(QStringLiteral("qosSnapshots"), QJsonObject{});
    QString saveError;
    if (!saveState(&saveError)) {
        if (error) *error = saveError;
        return false;
    }
    return true;
#else
    if (error) *error = QStringLiteral("O restauro da prioridade de tráfego só está disponível no Windows.");
    return false;
#endif
}

bool NetworkManager::setGameTrafficPriority(bool enabled)
{
    if (!ensureStateReady(QStringLiteral("Prioridade de jogo"))) return false;
    if (!isAdmin()) {
        emit operationFinished(false, QStringLiteral("Prioridade de jogo"),
            QStringLiteral("É necessário reiniciar o VYTRIX como administrador para alterar a prioridade de tráfego."));
        return false;
    }
    QString error;
    if (enabled) {
        if (!applyGameTrafficPolicies(&error)) {
            emit operationFinished(false, QStringLiteral("Prioridade de jogo"), error);
            return false;
        }
        m_gameTrafficPriority = true;
        m_gameTrafficStatus = QStringLiteral("QoS local ativo para o Fortnite e jogos em execução. Netflix e browsers ficam sem marcação.");
        emit gameTrafficChanged();
        emit operationFinished(true, QStringLiteral("Prioridade de jogo"), m_gameTrafficStatus);
        return true;
    }
    return restoreGameTrafficPriority();
}

bool NetworkManager::restoreGameTrafficPriority()
{
    if (!ensureStateReady(QStringLiteral("Prioridade de jogo"))) return false;
    if (!isAdmin()) {
        emit operationFinished(false, QStringLiteral("Prioridade de jogo"),
            QStringLiteral("É necessário reiniciar o VYTRIX como administrador para repor a prioridade de tráfego."));
        return false;
    }
    QString error;
    if (!removeGameTrafficPolicies(&error)) {
        emit operationFinished(false, QStringLiteral("Prioridade de jogo"), error);
        return false;
    }
    m_gameTrafficPriority = false;
    m_gameTrafficStatus = QStringLiteral("Prioridade de jogo desligada. As políticas QoS do VYTRIX foram removidas.");
    emit gameTrafficChanged();
    emit operationFinished(true, QStringLiteral("Prioridade de jogo"), m_gameTrafficStatus);
    return true;
}

void NetworkManager::syncGameTrafficTargets(const QStringList &imageNames)
{
    m_gameTrafficTargets = imageNames;
    if (!m_gameTrafficPriority || !m_stateReady || !isAdmin()) {
        emit gameTrafficChanged();
        return;
    }
    QString error;
    if (!applyGameTrafficPolicies(&error))
        m_gameTrafficStatus = error;
    else
        m_gameTrafficStatus = QStringLiteral("QoS local ativo para o Fortnite e jogos em execução. Netflix e browsers ficam sem marcação.");
    emit gameTrafficChanged();
}
