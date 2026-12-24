#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>

namespace vx::telemetry {

inline std::optional<double> cpuUsagePercent(std::uint64_t idleDelta,
                                             std::uint64_t kernelDelta,
                                             std::uint64_t userDelta)
{
    // GetSystemTimes reports kernel time including idle time.
    if (kernelDelta > UINT64_MAX - userDelta) return std::nullopt;
    const std::uint64_t total = kernelDelta + userDelta;
    if (total == 0 || idleDelta > total) return std::nullopt;
    const double busy = static_cast<double>(total - idleDelta);
    const double value = (busy / static_cast<double>(total)) * 100.0;
    if (!std::isfinite(value)) return std::nullopt;
    return std::clamp(value, 0.0, 100.0);
}

inline double boundedPercent(double value)
{
    if (!std::isfinite(value)) return 0.0;
    return std::clamp(value, 0.0, 100.0);
}

inline double bytesToGiB(std::uint64_t bytes)
{
    return static_cast<double>(bytes) / (1024.0 * 1024.0 * 1024.0);
}

} // namespace vx::telemetry
