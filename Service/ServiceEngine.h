#pragma once

#include "../Core/System/Service/ServiceProtocol.h"
#include "../Core/System/Service/WatchdogPolicy.h"
#include "../Core/System/Service/ServiceLedger.h"

#include <string>

#ifdef _WIN32
#include <windows.h>
#endif

namespace vytrix::service {

class ServiceEngine final {
public:
    bool initialize();
    bool beginBootCycle(bool &recoveryRequired);
    bool markBootHealthy();
    bool execute(const Request &request, Response &response);
    bool restoreAll(Response *response = nullptr);
    bool stateReady() const { return stateReady_; }

private:
#ifdef _WIN32
#pragma pack(push, 1)
    struct ServiceSnapshot {
        std::uint32_t valid;
        std::uint32_t id;
        std::uint32_t startType;
        std::uint32_t delayed;
    };
    struct TaskSnapshot {
        std::uint32_t valid;
        std::uint32_t id;
        std::uint32_t enabled;
    };
    struct GamePerfSnapshot {
        std::uint32_t valid;
        std::uint32_t id;
        std::uint32_t executableKeyExisted;
        std::uint32_t perfKeyExisted;
        std::uint32_t priorityValueExisted;
        std::uint32_t priorityValueType;
        std::uint32_t originalPriorityValue;
    };
    struct State {
        std::uint32_t magic;
        std::uint32_t version;
        std::uint32_t bytes;
        std::uint32_t pendingBoot;
        std::uint32_t failedBoots;
        std::uint32_t expertRestorePointReady;
        std::uint64_t bootKey;
        ServiceSnapshot services[7];
        TaskSnapshot tasks[4];
        GamePerfSnapshot gamePerf[kGamePerfTargetCount];
    };
#pragma pack(pop)

    bool loadState();
    bool saveState();
    bool restoreService(std::uint32_t id, DWORD *errorCode = nullptr);
    bool restoreTask(std::uint32_t id, DWORD *errorCode = nullptr);
    bool setGamePerfPriority(std::uint32_t id, DWORD priority, DWORD *errorCode = nullptr);
    bool restoreGamePerfPriority(std::uint32_t id, DWORD *errorCode = nullptr);
    // ---- Windows Services dinâmicos (ledger próprio, sem catálogo fixo) ----
    enum class RestoreOutcome { Restored, NothingToDo, Failed };
    bool loadLedger();
    bool saveLedger();
    bool migrateLegacyServices();
    bool disableService(const std::u16string &requested, std::uint32_t mode, Response &response, DWORD &error);
    RestoreOutcome restoreLedgerService(const std::u16string &name, DWORD &error, bool &warning);
    bool restoreServiceByName(const std::u16string &name, Response &response, DWORD &error);
    bool restoreAllServicesInternal(Response *response, DWORD *errorCode);
    bool setTaskEnabled(std::uint32_t id, bool enabled, DWORD *errorCode = nullptr);
    bool createRestorePoint(DWORD *errorCode = nullptr);
    bool restoreAllInternal(DWORD *errorCode = nullptr);
    static std::uint64_t currentBootKey();
    static void setMessage(Response &response, const char *message);
    State state_{};
    bool stateReady_ = false;
    vytrix::service::ServiceLedger ledger_;
    bool ledgerReady_ = false;
    std::uint64_t operationCounter_ = 0;
#endif
};

} // namespace vytrix::service
