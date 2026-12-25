#pragma once

// Classificação contextual de serviços do Windows (C++ puro, sem Windows.h nem Qt).
//
// É usada em DOIS sítios com os mesmos dados de entrada:
//   - na aplicação, para mostrar a análise e o resumo antes de executar;
//   - no serviço privilegiado (SYSTEM), que volta a recolher os factos do SCM
//     e repete a classificação no momento da alteração. A interface nunca é
//     a fonte de verdade.
//
// Regras de ouro:
//   - uma regra conhecida é apenas UMA das entradas; os factos reais da máquina
//     (dependentes, triggers, hardware detetado, tipo de arranque) podem sempre
//     retirar a elegibilidade, nunca criá-la;
//   - informação em falta é incerteza e a incerteza nunca autoriza uma alteração;
//   - serviços de terceiros, drivers e serviços por utilizador nunca são "Safe to Disable".

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace vytrix::service {

// Constantes do SCM replicadas para manter o ficheiro portátil/testável.
inline constexpr std::uint32_t kScTypeKernelDriver = 0x00000001;
inline constexpr std::uint32_t kScTypeFsDriver = 0x00000002;
inline constexpr std::uint32_t kScTypeAdapter = 0x00000004;
inline constexpr std::uint32_t kScTypeRecognizer = 0x00000008;
inline constexpr std::uint32_t kScTypeOwnProcess = 0x00000010;
inline constexpr std::uint32_t kScTypeShareProcess = 0x00000020;
inline constexpr std::uint32_t kScTypeUserTemplate = 0x00000040;
inline constexpr std::uint32_t kScTypeUserInstance = 0x00000080;
inline constexpr std::uint32_t kScTypeInteractive = 0x00000100;
inline constexpr std::uint32_t kScTypePackaged = 0x00000200;

inline constexpr std::uint32_t kScStartBoot = 0;
inline constexpr std::uint32_t kScStartSystem = 1;
inline constexpr std::uint32_t kScStartAuto = 2;
inline constexpr std::uint32_t kScStartDemand = 3;
inline constexpr std::uint32_t kScStartDisabled = 4;

inline constexpr std::uint32_t kScStateStopped = 1;
inline constexpr std::uint32_t kScStateRunning = 4;

enum class Category : std::uint8_t { Critical = 0, KeepEnabled = 1, Optional = 2, SafeToDisable = 3 };

// Só tem significado em SafeToDisable.
//   Conservative: inequivocamente dispensável (entra nos dois modos).
//   Extended:     dispensável nesta máquina, mas com perda de funcionalidade
//                 possível (só entra no modo abrangente).
enum class Tier : std::uint8_t { None = 0, Conservative = 1, Extended = 2 };

enum class DisableMode : std::uint32_t { Comprehensive = 1, Conservative = 2 };

struct DependentInfo {
    std::string name;
    std::uint32_t startType = kScStartDemand;
    std::uint32_t state = kScStateStopped;
};

struct ServiceFacts {
    std::string name;
    std::string displayName;
    std::string description;
    std::string imagePath;
    std::string account;
    std::uint32_t type = kScTypeShareProcess;
    std::uint32_t startType = kScStartDemand;
    std::uint32_t delayed = 0;
    std::uint32_t state = kScStateStopped;
    std::uint32_t triggerCount = 0;
    bool triggersKnown = true;
    bool dependentsKnown = true;
    bool infoComplete = true;     // false se a leitura da configuração falhou
    bool microsoftBinary = false; // executável dentro da pasta do Windows
    std::vector<std::string> dependencies;
    std::vector<DependentInfo> dependents;
};

struct MachineContext {
    bool complete = true; // false se alguma sondagem de hardware falhou
    bool hasBluetoothRadio = false;
    bool hasSmartCardReader = false;
    bool hasBiometricDevice = false;
    bool hasImagingDevice = false; // câmara ou scanner
    bool hasSensors = false;
    bool hasModem = false;
    bool isPortable = false;
    bool isDomainJoined = false;
    bool isServerSku = false;
    std::uint32_t windowsBuild = 0;
    // Funcionalidades detetadas como EM USO (nomes de serviço em minúsculas).
    std::vector<std::string> inUse;
};

struct Classification {
    Category category = Category::Optional;
    Tier tier = Tier::None;
    bool alreadyDisabled = false;
    bool stopAllowed = false;    // pode parar-se agora com segurança (sem dependentes ativos)
    std::string consequence;     // o que pode deixar de funcionar
    std::vector<std::string> reasons;
};

namespace detail {

inline std::string lower(std::string_view text)
{
    std::string out(text);
    for (char &c : out)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return out;
}

inline bool equalsNoCase(std::string_view a, std::string_view b)
{
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        char x = a[i], y = b[i];
        if (x >= 'A' && x <= 'Z') x = static_cast<char>(x - 'A' + 'a');
        if (y >= 'A' && y <= 'Z') y = static_cast<char>(y - 'A' + 'a');
        if (x != y) return false;
    }
    return true;
}

inline bool startsWithNoCase(std::string_view text, std::string_view prefix)
{
    return text.size() >= prefix.size() && equalsNoCase(text.substr(0, prefix.size()), prefix);
}

enum Gate : std::uint32_t {
    GateNone = 0,
    GateNoBluetooth = 1u << 0,
    GateNoSmartCard = 1u << 1,
    GateNoBiometric = 1u << 2,
    GateNoImaging = 1u << 3,
    GateNoSensors = 1u << 4,
    GateNoModem = 1u << 5,
    GateDesktop = 1u << 6,
    GateNotDomain = 1u << 7
};

enum class RuleKind : std::uint8_t { Critical, Keep, Optional, Candidate };

struct Rule {
    std::string_view name;
    RuleKind kind;
    Tier tier;
    std::uint32_t gates;
    bool triggerOk; // o serviço pode ser desativado mesmo que tenha triggers de arranque
    bool stopOk;    // pode ser parado imediatamente
    std::string_view consequence;
};

// Tabela de CONHECIMENTO (uma das entradas da decisão; os factos da máquina têm a última palavra).
inline constexpr Rule kRules[] = {
    // ---- Críticos: segurança, autenticação, base do sistema, rede, áudio, entrada, atualizações ----
    {"RpcSs", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"RpcEptMapper", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"DcomLaunch", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"LSM", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"SamSs", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"KeyIso", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"CryptSvc", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"EventLog", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"EventSystem", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"BFE", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"mpssvc", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"WinDefend", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"WdNisSvc", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"Sense", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"SecurityHealthService", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"wscsvc", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"Winmgmt", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"Schedule", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"Themes", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"UserManager", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"ProfSvc", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"gpsvc", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"PlugPlay", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"Power", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"Audiosrv", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"AudioEndpointBuilder", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"Dhcp", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"Dnscache", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"NlaSvc", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"nsi", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"netprofm", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"Netman", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"WlanSvc", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"Wcmsvc", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"LanmanWorkstation", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"BrokerInfrastructure", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"SystemEventsBroker", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"TimeBrokerSvc", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"CoreMessagingRegistrar", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"StateRepository", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"TrustedInstaller", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"wuauserv", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"UsoSvc", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"WaaSMedicSvc", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"BITS", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"Appinfo", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"ShellHWDetection", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"SENS", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"hidserv", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"VaultSvc", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"CDPSvc", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"DispBrokerDesktopSvc", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"UdkUserSvc", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"TextInputManagementService", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"InputService", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"DeviceInstall", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"DsmSvc", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"StorSvc", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"vds", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"msiserver", RuleKind::Critical, Tier::None, GateNone, false, false, ""},
    {"VYTRIXService", RuleKind::Critical, Tier::None, GateNone, false, false, ""},

    // ---- Manter ativos: funcionalidades correntes, jogos e componentes de aplicações ----
    {"WpnService", RuleKind::Keep, Tier::None, GateNone, false, false, ""},
    {"InstallService", RuleKind::Keep, Tier::None, GateNone, false, false, ""},
    {"ClipSVC", RuleKind::Keep, Tier::None, GateNone, false, false, ""},
    {"LicenseManager", RuleKind::Keep, Tier::None, GateNone, false, false, ""},
    {"AppXSvc", RuleKind::Keep, Tier::None, GateNone, false, false, ""},
    {"gamingservices", RuleKind::Keep, Tier::None, GateNone, false, false, ""},
    {"gamingservicesnet", RuleKind::Keep, Tier::None, GateNone, false, false, ""},
    {"GraphicsPerfSvc", RuleKind::Keep, Tier::None, GateNone, false, false, ""},
    {"nvcontainer", RuleKind::Keep, Tier::None, GateNone, false, false, ""},
    {"FontCache", RuleKind::Keep, Tier::None, GateNone, false, false, ""},
    {"Wcncsvc", RuleKind::Keep, Tier::None, GateNone, false, false, ""},
    {"LanmanServer", RuleKind::Keep, Tier::None, GateNone, false, false, ""},
    {"TokenBroker", RuleKind::Keep, Tier::None, GateNone, false, false, ""},
    {"NcbService", RuleKind::Keep, Tier::None, GateNone, false, false, ""},
    {"SharedAccess", RuleKind::Keep, Tier::None, GateNone, false, false, ""},
    {"iphlpsvc", RuleKind::Keep, Tier::None, GateNone, false, false, ""},
    {"DoSvc", RuleKind::Keep, Tier::None, GateNone, false, false, ""},

    // ---- Opcionais: podem ser dispensáveis, mas há funcionalidade que o utilizador pode usar ----
    {"SysMain", RuleKind::Optional, Tier::None, GateNone, false, false,
     "O efeito depende do disco e do uso; não há recomendação universal."},
    {"WSearch", RuleKind::Optional, Tier::None, GateNone, false, false,
     "A pesquisa de ficheiros e aplicações pode ficar mais lenta ou incompleta."},
    {"Spooler", RuleKind::Optional, Tier::None, GateNone, false, false,
     "Deixa de ser possível imprimir (incluindo para PDF)."},
    {"TermService", RuleKind::Optional, Tier::None, GateNone, false, false,
     "Deixa de ser possível aceder a este computador por Ambiente de Trabalho Remoto."},
    {"W32Time", RuleKind::Optional, Tier::None, GateNone, false, false,
     "O relógio deixa de sincronizar automaticamente."},
    {"XblAuthManager", RuleKind::Optional, Tier::None, GateNone, false, false,
     "A aplicação Xbox, o Game Pass e jogos da Microsoft Store podem deixar de iniciar sessão."},
    {"XblGameSave", RuleKind::Optional, Tier::None, GateNone, false, false,
     "Jogos da Microsoft Store podem deixar de sincronizar os progressos na nuvem."},
    {"XboxGipSvc", RuleKind::Optional, Tier::None, GateNone, false, false,
     "Acessórios Xbox podem deixar de funcionar corretamente."},
    {"XboxNetApiSvc", RuleKind::Optional, Tier::None, GateNone, false, false,
     "Funcionalidades de rede Xbox podem deixar de funcionar."},
    {"LxssManager", RuleKind::Optional, Tier::None, GateNone, false, false,
     "O WSL pode deixar de funcionar."},
    {"vmcompute", RuleKind::Optional, Tier::None, GateNone, false, false,
     "Máquinas virtuais e contentores podem deixar de funcionar."},
    {"vmms", RuleKind::Optional, Tier::None, GateNone, false, false,
     "O Hyper-V pode deixar de funcionar."},
    {"HvHost", RuleKind::Optional, Tier::None, GateNone, false, false,
     "O Hyper-V pode deixar de funcionar."},
    {"SSDPSRV", RuleKind::Optional, Tier::None, GateNone, false, false,
     "A descoberta de dispositivos de rede (UPnP) pode deixar de funcionar."},
    {"upnphost", RuleKind::Optional, Tier::None, GateNone, false, false,
     "Dispositivos UPnP partilhados por este computador podem deixar de funcionar."},
    {"fdPHost", RuleKind::Optional, Tier::None, GateNone, false, false,
     "A descoberta de dispositivos na rede local pode deixar de funcionar."},
    {"FDResPub", RuleKind::Optional, Tier::None, GateNone, false, false,
     "Este computador pode deixar de ser visível na rede local."},
    {"lmhosts", RuleKind::Optional, Tier::None, GateNone, false, false,
     "A resolução NetBIOS pode deixar de funcionar."},
    {"defragsvc", RuleKind::Optional, Tier::None, GateNone, false, false,
     "A otimização de unidades deixa de correr."},
    {"bthserv", RuleKind::Optional, Tier::None, GateNone, false, false,
     "Dispositivos Bluetooth podem deixar de funcionar."},
    {"WbioSrvc", RuleKind::Optional, Tier::None, GateNone, false, false,
     "O Windows Hello por impressão digital ou rosto pode deixar de funcionar."},

    // ---- Candidatos: Conservative (inequivocamente dispensáveis) ----
    {"DiagTrack", RuleKind::Candidate, Tier::Conservative, GateNone, false, true,
     "Reduz funções de diagnóstico e feedback do Windows."},
    {"dmwappushservice", RuleKind::Candidate, Tier::Conservative, GateNone, true, true,
     "Deixa de encaminhar mensagens WAP (funções de gestão que dependam delas)."},
    {"RetailDemo", RuleKind::Candidate, Tier::Conservative, GateNone, true, true,
     "O modo de demonstração de loja deixa de estar disponível."},
    {"RemoteRegistry", RuleKind::Candidate, Tier::Conservative, GateNone, true, true,
     "Deixa de ser possível editar o registo remotamente."},
    {"Fax", RuleKind::Candidate, Tier::Conservative, GateNoModem, false, true,
     "Deixa de ser possível enviar ou receber fax."},
    {"WMPNetworkSvc", RuleKind::Candidate, Tier::Conservative, GateNone, true, true,
     "Deixa de partilhar bibliotecas do Windows Media Player na rede."},

    // ---- Candidatos: Extended (dispensáveis NESTA máquina, com possível perda de funcionalidade) ----
    {"MapsBroker", RuleKind::Candidate, Tier::Extended, GateNone, true, true,
     "Mapas transferidos para uso offline deixam de ser geridos."},
    {"WerSvc", RuleKind::Candidate, Tier::Extended, GateNone, true, true,
     "Deixam de ser enviados relatórios de erros ao Windows."},
    {"PcaSvc", RuleKind::Candidate, Tier::Extended, GateNone, false, true,
     "O assistente de compatibilidade deixa de avisar sobre programas antigos."},
    {"lfsvc", RuleKind::Candidate, Tier::Extended, GateDesktop, true, true,
     "Aplicações deixam de obter a localização do computador."},
    {"TrkWks", RuleKind::Candidate, Tier::Extended, GateNotDomain, false, true,
     "Atalhos para ficheiros movidos entre volumes NTFS deixam de ser seguidos."},
    {"PhoneSvc", RuleKind::Candidate, Tier::Extended, GateNone, true, true,
     "A ligação ao telemóvel (Phone Link) pode deixar de funcionar."},
    {"WalletService", RuleKind::Candidate, Tier::Extended, GateNone, true, true,
     "Objetos de carteira usados por aplicações deixam de estar disponíveis."},
    {"BTAGService", RuleKind::Candidate, Tier::Extended, GateNoBluetooth, true, true,
     "Áudio Bluetooth deixa de estar disponível."},
    {"BthAvctpSvc", RuleKind::Candidate, Tier::Extended, GateNoBluetooth, true, true,
     "Controlo de áudio Bluetooth deixa de estar disponível."},
    {"SCardSvr", RuleKind::Candidate, Tier::Extended, GateNoSmartCard | GateNotDomain, true, true,
     "Cartões inteligentes deixam de poder ser usados."},
    {"ScDeviceEnum", RuleKind::Candidate, Tier::Extended, GateNoSmartCard | GateNotDomain, true, true,
     "Leitores de cartões inteligentes deixam de ser enumerados."},
    {"SCPolicySvc", RuleKind::Candidate, Tier::Extended, GateNoSmartCard | GateNotDomain, true, true,
     "O bloqueio ao remover o cartão inteligente deixa de funcionar."},
    {"SensorService", RuleKind::Candidate, Tier::Extended, GateNoSensors | GateDesktop, true, true,
     "Sensores deixam de ser geridos."},
    {"SensrSvc", RuleKind::Candidate, Tier::Extended, GateNoSensors | GateDesktop, true, true,
     "A monitorização de sensores deixa de funcionar."},
    {"SensorDataService", RuleKind::Candidate, Tier::Extended, GateNoSensors | GateDesktop, true, true,
     "Dados de sensores deixam de estar disponíveis."},
    {"stisvc", RuleKind::Candidate, Tier::Extended, GateNoImaging, true, true,
     "Scanners e câmaras deixam de poder ser usados."},
    {"FrameServer", RuleKind::Candidate, Tier::Extended, GateNoImaging, true, true,
     "Câmaras deixam de poder ser usadas por várias aplicações."},
    {"FrameServerMonitor", RuleKind::Candidate, Tier::Extended, GateNoImaging, true, true,
     "A monitorização de câmaras deixa de funcionar."},
};

inline const Rule *findRule(std::string_view name)
{
    for (const Rule &rule : kRules)
        if (equalsNoCase(rule.name, name)) return &rule;
    return nullptr;
}

// Componentes de terceiros cuja desativação pode comprometer segurança ou anti-batota.
inline bool looksLikeSecurityOrAntiCheat(std::string_view name)
{
    static constexpr std::string_view prefixes[] = {
        "easyanticheat", "beservice", "battleye", "vgc", "vgk", "faceit", "eseadriver",
        "mbam", "avast", "avg", "kaspersky", "avp", "mcafee", "mfe", "norton", "ns", "bdservicehost",
        "vsserv", "sophos", "eset", "ekrn", "crowdstrike", "csagent", "cbdefense", "wrsvc", "webroot"
    };
    for (std::string_view p : prefixes)
        if (startsWithNoCase(name, p) && (p.size() >= 4 || name.size() == p.size())) return true;
    return false;
}

inline bool isDriverType(std::uint32_t type)
{
    return (type & (kScTypeKernelDriver | kScTypeFsDriver | kScTypeAdapter | kScTypeRecognizer)) != 0;
}

inline bool startTypeSupported(std::uint32_t startType)
{
    return startType == kScStartAuto || startType == kScStartDemand || startType == kScStartDisabled;
}

} // namespace detail

// Valores de arranque que o ledger consegue guardar e repor fielmente.
inline constexpr bool ledgerStartTypeValid(std::uint32_t startType)
{
    return startType <= kScStartDisabled;
}

inline Classification classify(const ServiceFacts &facts, const MachineContext &ctx)
{
    using namespace detail;
    Classification out;
    out.alreadyDisabled = facts.startType == kScStartDisabled;

    const auto keep = [&](Category c, std::string reason, const std::string &consequence = {}) {
        out.category = c;
        out.tier = Tier::None;
        out.stopAllowed = false;
        out.reasons.push_back(std::move(reason));
        if (!consequence.empty()) out.consequence = consequence;
        return out;
    };

    if (!facts.infoComplete)
        return keep(Category::KeepEnabled, "Não foi possível ler toda a configuração do serviço (incerteza: não alterar).");
    if (isDriverType(facts.type))
        return keep(Category::Critical, "Driver do sistema: nunca é gerido pelo VYTRIX.");
    if ((facts.type & (kScTypeUserTemplate | kScTypeUserInstance)) != 0)
        return keep(Category::KeepEnabled, "Serviço por utilizador (instância de sessão): não é alterado.");
    if ((facts.type & (kScTypeOwnProcess | kScTypeShareProcess)) == 0)
        return keep(Category::KeepEnabled, "Tipo de serviço não reconhecido: não alterar.");

    const Rule *rule = findRule(facts.name);
    if (!rule) {
        if (!facts.microsoftBinary) {
            if (looksLikeSecurityOrAntiCheat(facts.name))
                return keep(Category::Critical, "Componente de segurança ou anti-batota de terceiros.");
            return keep(Category::KeepEnabled,
                        "Componente de uma aplicação instalada. O VYTRIX não altera serviços de terceiros automaticamente.");
        }
        return keep(Category::Optional, "Serviço do Windows sem avaliação específica: preservado por precaução.");
    }

    switch (rule->kind) {
    case RuleKind::Critical:
        return keep(Category::Critical, "Essencial para o funcionamento base, segurança, rede, áudio, entrada ou atualizações.");
    case RuleKind::Keep:
        return keep(Category::KeepEnabled, "Usado por funcionalidades correntes, jogos ou aplicações.");
    case RuleKind::Optional:
        return keep(Category::Optional, "Pode ser dispensável, mas afeta uma funcionalidade que poderá usar.",
                    std::string(rule->consequence));
    case RuleKind::Candidate:
        break;
    }

    // ---- candidato: os factos da máquina podem retirar a elegibilidade ----
    const std::string consequence(rule->consequence);

    if (!facts.microsoftBinary)
        return keep(Category::KeepEnabled, "O executável não está na pasta do Windows: tratado como componente de terceiros.", consequence);
    if (ctx.isServerSku)
        return keep(Category::Optional, "Windows Server: avaliação conservadora, não alterado automaticamente.", consequence);
    if (!startTypeSupported(facts.startType))
        return keep(Category::KeepEnabled, "Tipo de arranque que o VYTRIX não consegue repor fielmente: protegido.", consequence);
    if (!facts.dependentsKnown)
        return keep(Category::KeepEnabled, "Não foi possível verificar os serviços dependentes.", consequence);
    for (const DependentInfo &dep : facts.dependents) {
        if (dep.startType != kScStartDisabled)
            return keep(Category::KeepEnabled, "O serviço \"" + dep.name + "\" depende dele.", consequence);
    }
    if (!facts.triggersKnown)
        return keep(Category::Optional, "Não foi possível verificar os triggers de arranque do serviço.", consequence);
    if (facts.triggerCount > 0 && !rule->triggerOk)
        return keep(Category::Optional, "Inicia-se por trigger (quando uma funcionalidade é usada); estar parado não significa que seja inútil.", consequence);

    const std::string key = lower(facts.name);
    if (std::find(ctx.inUse.begin(), ctx.inUse.end(), key) != ctx.inUse.end())
        return keep(Category::KeepEnabled, "A funcionalidade associada foi detetada em uso nesta máquina.", consequence);

    const auto hardware = [&](std::uint32_t gate, bool present, const char *) {
        return (rule->gates & gate) != 0 && (present || !ctx.complete);
    };
    if (hardware(GateNoBluetooth, ctx.hasBluetoothRadio, ""))
        return keep(Category::KeepEnabled, ctx.complete ? "Foi detetado um rádio Bluetooth." : "Hardware não verificado por completo.", consequence);
    if (hardware(GateNoSmartCard, ctx.hasSmartCardReader, ""))
        return keep(Category::KeepEnabled, ctx.complete ? "Foi detetado um leitor de cartões inteligentes." : "Hardware não verificado por completo.", consequence);
    if (hardware(GateNoBiometric, ctx.hasBiometricDevice, ""))
        return keep(Category::KeepEnabled, ctx.complete ? "Foi detetado um dispositivo biométrico." : "Hardware não verificado por completo.", consequence);
    if (hardware(GateNoImaging, ctx.hasImagingDevice, ""))
        return keep(Category::KeepEnabled, ctx.complete ? "Foi detetada uma câmara ou scanner." : "Hardware não verificado por completo.", consequence);
    if (hardware(GateNoSensors, ctx.hasSensors, ""))
        return keep(Category::KeepEnabled, ctx.complete ? "Foram detetados sensores." : "Hardware não verificado por completo.", consequence);
    if (hardware(GateNoModem, ctx.hasModem, ""))
        return keep(Category::KeepEnabled, ctx.complete ? "Foi detetado um modem." : "Hardware não verificado por completo.", consequence);
    if ((rule->gates & GateDesktop) != 0 && (ctx.isPortable || !ctx.complete))
        return keep(Category::Optional, "Computador portátil: a funcionalidade pode ser usada em movimento.", consequence);
    if ((rule->gates & GateNotDomain) != 0 && ctx.isDomainJoined)
        return keep(Category::Optional, "Computador num domínio: serviço preservado.", consequence);

    out.category = Category::SafeToDisable;
    out.tier = rule->tier;
    out.consequence = consequence;
    out.stopAllowed = rule->stopOk;
    out.reasons.push_back(rule->tier == Tier::Conservative
        ? "Verificado como dispensável e de baixo risco nesta máquina."
        : "Dispensável nesta máquina, mas pode afetar uma funcionalidade opcional.");
    if (out.alreadyDisabled) out.reasons.push_back("Já está desativado: não será alterado.");
    return out;
}

// O serviço privilegiado usa esta mesma função antes de cada alteração.
inline bool eligibleForMode(DisableMode mode, const Classification &c)
{
    if (c.category != Category::SafeToDisable || c.alreadyDisabled) return false;
    if (mode == DisableMode::Conservative) return c.tier == Tier::Conservative;
    return mode == DisableMode::Comprehensive;
}

inline const char *categoryName(Category c)
{
    switch (c) {
    case Category::Critical: return "Critical";
    case Category::KeepEnabled: return "Keep Enabled";
    case Category::Optional: return "Optional";
    case Category::SafeToDisable: return "Safe to Disable";
    }
    return "Optional";
}

} // namespace vytrix::service
