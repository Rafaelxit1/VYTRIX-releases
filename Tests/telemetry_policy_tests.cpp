#include "TelemetryPolicy.h"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

namespace {
int failures = 0;
void check(bool condition, const char *label)
{
    if (!condition) {
        std::cerr << "[FAIL] " << label << '\n';
        ++failures;
    }
}
}

int main()
{
    using vx::telemetry::boundedPercent;
    using vx::telemetry::bytesToGiB;
    using vx::telemetry::cpuUsagePercent;

    const auto half = cpuUsagePercent(50, 100, 0);
    check(half && std::abs(*half - 50.0) < 0.001, "CPU 50 percent from kernel/idle deltas");

    const auto userBusy = cpuUsagePercent(20, 50, 50);
    check(userBusy && std::abs(*userBusy - 80.0) < 0.001, "CPU busy includes user time");

    const auto idle = cpuUsagePercent(100, 100, 0);
    check(idle && std::abs(*idle) < 0.001, "CPU idle is zero");

    const auto full = cpuUsagePercent(0, 100, 0);
    check(full && std::abs(*full - 100.0) < 0.001, "CPU full load is 100");

    check(!cpuUsagePercent(0, 0, 0), "zero total interval is unavailable");
    check(!cpuUsagePercent(11, 10, 0), "idle delta greater than total is rejected");
    check(!cpuUsagePercent(0, std::numeric_limits<std::uint64_t>::max(), 1), "overflow is rejected");

    check(std::abs(boundedPercent(120.0) - 100.0) < 0.001, "percentage upper bound");
    check(std::abs(boundedPercent(-5.0)) < 0.001, "percentage lower bound");
    check(std::abs(boundedPercent(std::numeric_limits<double>::quiet_NaN())) < 0.001, "NaN percentage becomes zero");
    check(std::abs(bytesToGiB(1024ULL * 1024ULL * 1024ULL) - 1.0) < 0.001, "bytes to GiB conversion");

    std::cout << (failures == 0 ? "11 telemetry policy checks passed\n" : "Telemetry policy checks failed\n");
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
