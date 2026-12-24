#pragma once

#include <cstdint>

namespace vytrix::service {

struct WatchdogState {
    std::uint64_t bootKey = 0;
    std::uint32_t pendingBoot = 0;
    std::uint32_t failedBoots = 0;
};

// O boot key é estimado a partir da hora UTC menos GetTickCount64(). As duas
// APIs são consultadas em instantes ligeiramente diferentes; tolerar 5 segundos
// evita contar um restart do serviço como um novo arranque do Windows.
inline constexpr std::uint64_t kBootKeyTolerance100ns = 5ull * 10'000'000ull;

inline constexpr bool sameBoot(std::uint64_t previous, std::uint64_t current)
{
    if (previous == 0 || current == 0) return false;
    const std::uint64_t difference = previous > current ? previous - current : current - previous;
    return difference <= kBootKeyTolerance100ns;
}

inline constexpr bool beginBoot(WatchdogState &state, std::uint64_t currentBootKey)
{
    if (!sameBoot(state.bootKey, currentBootKey)) {
        if (state.pendingBoot != 0 && state.failedBoots < 2)
            ++state.failedBoots;
        state.pendingBoot = 1;
        state.bootKey = currentBootKey;
    }
    return state.failedBoots >= 2;
}

inline constexpr void markHealthy(WatchdogState &state)
{
    state.pendingBoot = 0;
    state.failedBoots = 0;
}

} // namespace vytrix::service
