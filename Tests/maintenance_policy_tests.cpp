#include "Maintenance/MaintenancePolicy.h"

#include <iostream>
#include <string_view>

int main()
{
    int failures = 0;
    int checks = 0;
    const auto check = [&](bool condition, const char *name) {
        ++checks;
        if (!condition) { ++failures; std::cerr << "FAIL: " << name << '\n'; }
    };
    using namespace vytrix::maintenance;
    check(isAllowedCleanerTarget("user_temp"), "user temp allowlisted");
    check(isAllowedCleanerTarget("shader_cache"), "shader cache allowlisted");
    check(isAllowedCleanerTarget("browser_cache"), "browser cache allowlisted");
    check(isAllowedCleanerTarget("launcher_cache"), "launcher cache allowlisted");
    check(isAllowedCleanerTarget("crash_dumps"), "crash dumps allowlisted");
    check(!isAllowedCleanerTarget("C:/Windows/WinSxS"), "arbitrary path denied");
    check(!isAllowedCleanerTarget("windows_update"), "windows update target denied");
    check(cleanerTargetRequiresStoppedApps("browser_cache"), "browser caches require browsers closed");
    check(cleanerTargetRequiresStoppedApps("launcher_cache"), "launcher caches require launchers closed");
    check(cleanerTargetOptInOnly("crash_dumps"), "crash dumps opt in only");
    check(!cleanerTargetOptInOnly("user_temp"), "temp not opt in only");
    check(isMutableStartupSource("user_run_64"), "user run 64 editable");
    check(isMutableStartupSource("user_run_32"), "user run 32 editable");
    check(isMutableStartupSource("user_startup_folder"), "user startup editable");
    check(!isMutableStartupSource("machine_run_64"), "machine run read only");
    check(!isMutableStartupSource("user_runonce_64"), "runonce read only");
    check(isKnownStartupSource("common_startup_folder"), "common startup recognised read only");
    check(isEligibleForCleanup(3600), "one hour file eligible");
    check(!isEligibleForCleanup(3599), "recent file skipped");
    check(!canDeleteComponentStoreManually(), "component store cannot be manually deleted");
    check(isSafeStartupFileExtension("lnk"), "lnk startup shortcut allowed");
    check(isSafeStartupFileExtension("url"), "url startup shortcut allowed");
    check(!isSafeStartupFileExtension("exe"), "startup executable file not moved");
    std::cout << checks << " checks, " << failures << " failures\n";
    return failures == 0 ? 0 : 1;
}
