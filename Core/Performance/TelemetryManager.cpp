#include "TelemetryManager.h"

#include "TelemetryPolicy.h"

#include <QByteArray>
#include <QDateTime>
#include <QVariantMap>

#include <algorithm>
#include <cmath>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <pdh.h>
#include <pdhmsg.h>
#endif

TelemetryManager::TelemetryManager(QObject *parent)
    : QObject(parent)
{
#ifdef _WIN32
    if (PdhOpenQueryW(nullptr, 0, &m_gpuQuery) == ERROR_SUCCESS && m_gpuQuery) {
        // O contador é opcional: em alguns drivers/builds do Windows não existe.
        // Usa o motor 3D mais ocupado, não a soma dos motores, que poderia ultrapassar 100%.
        const PDH_STATUS addStatus = PdhAddEnglishCounterW(
            m_gpuQuery, L"\\GPU Engine(*)\\Utilization Percentage", 0, &m_gpuCounter);
        if (addStatus == ERROR_SUCCESS && m_gpuCounter) {
            m_gpuCounterReady = PdhCollectQueryData(m_gpuQuery) == ERROR_SUCCESS;
        }
    }
#endif

    m_timer.setInterval(1000);
    m_timer.setTimerType(Qt::CoarseTimer);
    connect(&m_timer, &QTimer::timeout, this, &TelemetryManager::sample);
    sample();
    m_timer.start();
}

TelemetryManager::~TelemetryManager()
{
#ifdef _WIN32
    if (m_gpuQuery) PdhCloseQuery(m_gpuQuery);
#endif
}

void TelemetryManager::refresh()
{
    sample();
}

void TelemetryManager::sample()
{
    sampleCpu();
    sampleMemory();
    sampleGpu();

    QVariantMap point;
    point.insert(QStringLiteral("time"), QDateTime::currentMSecsSinceEpoch());
    point.insert(QStringLiteral("cpu"), m_cpuAvailable ? m_cpuUsage : -1.0);
    point.insert(QStringLiteral("ram"), m_ramAvailable ? m_ramUsage : -1.0);
    point.insert(QStringLiteral("gpu"), m_gpuAvailable ? m_gpuUsage : -1.0);
    m_history.append(point);
    constexpr int maxSamples = 60;
    if (m_history.size() > maxSamples)
        m_history.remove(0, m_history.size() - maxSamples);

    m_ready = m_cpuAvailable || m_ramAvailable;
    emit metricsChanged();
}

void TelemetryManager::sampleCpu()
{
#ifdef _WIN32
    FILETIME idle{}, kernel{}, user{};
    if (!GetSystemTimes(&idle, &kernel, &user)) {
        m_cpuAvailable = false;
        return;
    }
    const auto toU64 = [](const FILETIME &value) -> std::uint64_t {
        ULARGE_INTEGER result{};
        result.LowPart = value.dwLowDateTime;
        result.HighPart = value.dwHighDateTime;
        return result.QuadPart;
    };
    const std::uint64_t idleNow = toU64(idle);
    const std::uint64_t kernelNow = toU64(kernel);
    const std::uint64_t userNow = toU64(user);
    if (!m_hasPreviousCpuTimes) {
        m_previousIdle = idleNow;
        m_previousKernel = kernelNow;
        m_previousUser = userNow;
        m_hasPreviousCpuTimes = true;
        m_cpuAvailable = false;
        return;
    }
    if (idleNow < m_previousIdle || kernelNow < m_previousKernel || userNow < m_previousUser) {
        m_previousIdle = idleNow;
        m_previousKernel = kernelNow;
        m_previousUser = userNow;
        m_cpuAvailable = false;
        return;
    }
    const auto usage = vx::telemetry::cpuUsagePercent(
        idleNow - m_previousIdle, kernelNow - m_previousKernel, userNow - m_previousUser);
    m_previousIdle = idleNow;
    m_previousKernel = kernelNow;
    m_previousUser = userNow;
    if (!usage) {
        m_cpuAvailable = false;
        return;
    }
    m_cpuUsage = *usage;
    m_cpuAvailable = true;
#else
    m_cpuAvailable = false;
#endif
}

void TelemetryManager::sampleMemory()
{
#ifdef _WIN32
    MEMORYSTATUSEX memory{};
    memory.dwLength = sizeof(memory);
    if (!GlobalMemoryStatusEx(&memory) || memory.ullTotalPhys == 0) {
        m_ramAvailable = false;
        return;
    }
    const std::uint64_t used = memory.ullTotalPhys - std::min(memory.ullTotalPhys, memory.ullAvailPhys);
    m_ramUsage = vx::telemetry::boundedPercent(
        (static_cast<double>(used) / static_cast<double>(memory.ullTotalPhys)) * 100.0);
    m_ramUsedGb = vx::telemetry::bytesToGiB(used);
    m_ramTotalGb = vx::telemetry::bytesToGiB(memory.ullTotalPhys);
    m_ramAvailable = true;
#else
    m_ramAvailable = false;
#endif
}

void TelemetryManager::sampleGpu()
{
#ifdef _WIN32
    if (!m_gpuCounterReady || !m_gpuQuery || !m_gpuCounter
        || PdhCollectQueryData(m_gpuQuery) != ERROR_SUCCESS) {
        m_gpuAvailable = false;
        return;
    }
    DWORD bytes = 0;
    DWORD count = 0;
    PDH_STATUS status = PdhGetFormattedCounterArrayW(m_gpuCounter, PDH_FMT_DOUBLE,
                                                      &bytes, &count, nullptr);
    if (status != PDH_MORE_DATA || bytes == 0) {
        m_gpuAvailable = false;
        return;
    }
    QByteArray buffer(static_cast<qsizetype>(bytes), Qt::Uninitialized);
    auto *items = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W *>(buffer.data());
    status = PdhGetFormattedCounterArrayW(m_gpuCounter, PDH_FMT_DOUBLE,
                                           &bytes, &count, items);
    if (status != ERROR_SUCCESS) {
        m_gpuAvailable = false;
        return;
    }
    double busiest3dEngine = 0.0;
    bool found3dEngine = false;
    for (DWORD i = 0; i < count; ++i) {
        if (!items[i].szName
            || (items[i].FmtValue.CStatus != PDH_CSTATUS_VALID_DATA
                && items[i].FmtValue.CStatus != PDH_CSTATUS_NEW_DATA)
            || !std::isfinite(items[i].FmtValue.doubleValue)) continue;
        const QString instance = QString::fromWCharArray(items[i].szName);
        if (!instance.contains(QStringLiteral("_engtype_3D"), Qt::CaseInsensitive)) continue;
        busiest3dEngine = std::max(busiest3dEngine, items[i].FmtValue.doubleValue);
        found3dEngine = true;
    }
    m_gpuAvailable = found3dEngine;
    if (found3dEngine)
        m_gpuUsage = vx::telemetry::boundedPercent(busiest3dEngine);
#else
    m_gpuAvailable = false;
#endif
}
