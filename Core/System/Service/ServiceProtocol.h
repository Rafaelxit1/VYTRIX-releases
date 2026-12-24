#pragma once

#include <cstddef>
#include <cstdint>

namespace vytrix::service {

inline constexpr std::uint32_t kProtocolMagic = 0x58525456; // "VTRX" little-endian
inline constexpr std::uint32_t kProtocolVersion = 3;
inline constexpr std::uint32_t kPipeAckMagic = 0x4B415856; // "VXAK"
inline constexpr wchar_t kPipeName[] = L"\\\\.\\pipe\\VYTRIX.Service.v3";
inline constexpr wchar_t kServiceName[] = L"VYTRIXService";
inline constexpr wchar_t kServiceDisplayName[] = L"VYTRIX Privileged Service";

// IDs compilados no cliente e no serviço. Nunca são aceites nomes/caminhos arbitrários.
enum class Action : std::uint32_t {
    Ping = 1,
    GetStatus = 2,
    MarkBootHealthy = 3,
    SetTaskEnabled = 12,
    RestoreTask = 13,
    CreateRestorePoint = 20,
    RestoreAll = 21,
    SetGamePerfPriority = 30,
    RestoreGamePerfPriority = 31,
    // Windows Services dinâmicos (v3). O nome vem no payload e é revalidado no serviço SYSTEM.
    DisableService = 40,      // value = DisableMode (1 abrangente, 2 conservador)
    RestoreServiceByName = 41,
    RestoreAllServices = 42,  // só serviços do ledger; nunca tarefas, PerfOptions ou energia
    ListLedgerEntry = 43      // só leitura: resourceId = índice; devolve o nome em message
};

enum class TaskId : std::uint32_t {
    CompatibilityAppraiser = 0,
    ProgramDataUpdater = 1,
    CeipConsolidator = 2,
    UsbCeip = 3
};

enum class GamePerfTargetId : std::uint32_t {
    Fortnite = 0,
    FortniteEac = 1,
    Valorant = 2,
    CounterStrike2 = 3,
    GrandTheftAutoV = 4,
    ApexLegends = 5,
    RocketLeague = 6,
    Overwatch2 = 7,
    Roblox = 8,
    LeagueOfLegends = 9,
    RainbowSixSiege = 10,
    Destiny2 = 11,
    Minecraft = 12
};

inline constexpr std::uint32_t kGamePerfTargetCount = 13;
inline constexpr std::uint32_t kIfeoAboveNormalValue = 6; // Community-documented PerfOptions value; not an official Windows contract.

inline constexpr std::size_t kMaxServiceName = 256; // limite do SCM
inline constexpr std::uint32_t kMaxLedgerListIndex = 1024;
inline constexpr std::uint32_t kModeComprehensive = 1;
inline constexpr std::uint32_t kModeConservative = 2;

// Bits adicionais de Response::flags (os bits 2..14 pertencem aos snapshots PerfOptions).
inline constexpr std::uint32_t kFlagServiceStoppedNow = 1u << 20;
inline constexpr std::uint32_t kFlagServiceSkipped = 1u << 21;

#pragma pack(push, 1)
struct Request {
    std::uint32_t magic = kProtocolMagic;
    std::uint32_t version = kProtocolVersion;
    std::uint32_t action = 0;
    std::uint32_t resourceId = 0;
    std::uint32_t value = 0;
    std::uint32_t flags = 0;
    std::uint64_t requestId = 0;
    // Nome interno do serviço (UTF-16, terminado em zero, resto a zeros). Só é usado
    // pelas ações DisableService e RestoreServiceByName; nas restantes tem de estar vazio.
    char16_t serviceName[kMaxServiceName + 1]{};
};

struct Response {
    std::uint32_t magic = kProtocolMagic;
    std::uint32_t version = kProtocolVersion;
    std::uint32_t status = 1; // 0 = sucesso
    std::uint32_t win32Error = 0;
    std::uint32_t failedBoots = 0;
    std::uint32_t snapshotCount = 0;
    std::uint32_t okCount = 0;
    std::uint32_t failCount = 0;
    std::uint32_t skipCount = 0;
    std::uint32_t flags = 0; // bit 0: arranque pendente; bit 1: ponto de restauro Expert; bits 2..(1+kGamePerfTargetCount): snapshots IFEO por alvo
    char message[192]{};
};
#pragma pack(pop)

static_assert(sizeof(Request) == 32 + (kMaxServiceName + 1) * 2, "The VYTRIX service request wire format changed.");
static_assert(sizeof(Response) == 232, "The VYTRIX service response wire format changed.");

// Nome sintaticamente válido: 1..256 chars, sem controlo nem separadores, terminado e
// com zeros até ao fim. A existência e a política são verificadas no serviço SYSTEM.
inline bool serviceNameWellFormed(const Request &request)
{
    std::size_t length = 0;
    while (length <= kMaxServiceName && request.serviceName[length] != u'\0') {
        const char16_t c = request.serviceName[length];
        if (c < 0x20 || c == u'\\' || c == u'/' || c == 0xFFFF) return false;
        ++length;
    }
    if (length == 0 || length > kMaxServiceName) return false;
    for (std::size_t i = length; i <= kMaxServiceName; ++i)
        if (request.serviceName[i] != u'\0') return false;
    return true;
}

inline bool serviceNameEmpty(const Request &request)
{
    for (std::size_t i = 0; i <= kMaxServiceName; ++i)
        if (request.serviceName[i] != u'\0') return false;
    return true;
}

inline constexpr bool isManagedTask(std::uint32_t id)
{
    return id <= static_cast<std::uint32_t>(TaskId::UsbCeip);
}

inline bool validate(const Request &request)
{
    if (request.magic != kProtocolMagic || request.version != kProtocolVersion || request.flags != 0)
        return false;

    const auto action = static_cast<Action>(request.action);
    const bool namedAction = action == Action::DisableService || action == Action::RestoreServiceByName;
    if (namedAction ? !serviceNameWellFormed(request) : !serviceNameEmpty(request)) return false;
    switch (action) {
    case Action::Ping:
    case Action::GetStatus:
    case Action::MarkBootHealthy:
    case Action::CreateRestorePoint:
    case Action::RestoreAll:
    case Action::RestoreAllServices:
        return request.resourceId == 0 && request.value == 0;
    case Action::DisableService:
        return request.resourceId == 0 &&
               (request.value == kModeComprehensive || request.value == kModeConservative);
    case Action::RestoreServiceByName:
        return request.resourceId == 0 && request.value == 0;
    case Action::ListLedgerEntry:
        return request.resourceId < kMaxLedgerListIndex && request.value == 0;
    case Action::SetTaskEnabled:
        return isManagedTask(request.resourceId) && request.value <= 1;
    case Action::SetGamePerfPriority:
        // Retirada na Fase 17: o módulo Expert foi removido e nenhuma interface aplica PerfOptions.
        // O restauro (RestoreGamePerfPriority) mantém-se para reverter alterações de versões anteriores.
        return false;
    case Action::RestoreGamePerfPriority:
        return request.resourceId < kGamePerfTargetCount && request.value == 0;
    case Action::RestoreTask:
        return isManagedTask(request.resourceId) && request.value == 0;
    default:
        return false;
    }
}

} // namespace vytrix::service
