#pragma once

#include <array>
#include <cstdint>
#include <string_view>

namespace vytrix::maintenance {

struct CleanerTarget {
    std::string_view id;
    bool requiresStoppedApps;
    bool optInOnly;
};

inline constexpr std::array<CleanerTarget, 5> kCleanerTargets{{
    {"user_temp", false, false},
    {"shader_cache", false, false},
    {"browser_cache", true, false},
    {"launcher_cache", true, false},
    {"crash_dumps", false, true}
}};

inline constexpr bool isAllowedCleanerTarget(std::string_view id)
{
    for (const auto &target : kCleanerTargets)
        if (target.id == id) return true;
    return false;
}

inline constexpr bool cleanerTargetRequiresStoppedApps(std::string_view id)
{
    for (const auto &target : kCleanerTargets)
        if (target.id == id) return target.requiresStoppedApps;
    return false;
}

inline constexpr bool cleanerTargetOptInOnly(std::string_view id)
{
    for (const auto &target : kCleanerTargets)
        if (target.id == id) return target.optInOnly;
    return false;
}

// Only the current user's classic Run values and personal Startup folder may
// be modified. Machine-wide entries and transient RunOnce entries are read-only.
inline constexpr bool isMutableStartupSource(std::string_view source)
{
    return source == "user_run_64" || source == "user_run_32" ||
           source == "user_startup_folder";
}

inline constexpr bool isKnownStartupSource(std::string_view source)
{
    return isMutableStartupSource(source) || source == "user_runonce_64" ||
           source == "user_runonce_32" || source == "machine_run_64" ||
           source == "machine_run_32" || source == "machine_runonce_64" ||
           source == "machine_runonce_32" || source == "common_startup_folder";
}

inline constexpr bool isEligibleForCleanup(std::uint64_t modifiedAgeSeconds,
                                           std::uint64_t minimumAgeSeconds = 3600)
{
    return modifiedAgeSeconds >= minimumAgeSeconds;
}

inline constexpr bool isSafeStartupFileExtension(std::string_view extension)
{
    return extension == "lnk" || extension == "url";
}

inline constexpr bool canDeleteComponentStoreManually()
{
    return false; // WinSxS is handled only by supported Windows servicing tools.
}

} // namespace vytrix::maintenance
