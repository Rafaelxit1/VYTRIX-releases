#pragma once

#include <QObject>
#include <QTimer>
#include <QVariantList>

#include <cstdint>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <pdh.h>
#endif

class TelemetryManager final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool ready READ ready NOTIFY metricsChanged)
    Q_PROPERTY(bool cpuAvailable READ cpuAvailable NOTIFY metricsChanged)
    Q_PROPERTY(double cpuUsage READ cpuUsage NOTIFY metricsChanged)
    Q_PROPERTY(bool ramAvailable READ ramAvailable NOTIFY metricsChanged)
    Q_PROPERTY(double ramUsage READ ramUsage NOTIFY metricsChanged)
    Q_PROPERTY(double ramUsedGb READ ramUsedGb NOTIFY metricsChanged)
    Q_PROPERTY(double ramTotalGb READ ramTotalGb NOTIFY metricsChanged)
    Q_PROPERTY(bool gpuAvailable READ gpuAvailable NOTIFY metricsChanged)
    Q_PROPERTY(double gpuUsage READ gpuUsage NOTIFY metricsChanged)
    Q_PROPERTY(QString gpuLabel READ gpuLabel CONSTANT)
    Q_PROPERTY(QVariantList history READ history NOTIFY metricsChanged)

public:
    explicit TelemetryManager(QObject *parent = nullptr);
    ~TelemetryManager() override;

    bool ready() const { return m_ready; }
    bool cpuAvailable() const { return m_cpuAvailable; }
    double cpuUsage() const { return m_cpuUsage; }
    bool ramAvailable() const { return m_ramAvailable; }
    double ramUsage() const { return m_ramUsage; }
    double ramUsedGb() const { return m_ramUsedGb; }
    double ramTotalGb() const { return m_ramTotalGb; }
    bool gpuAvailable() const { return m_gpuAvailable; }
    double gpuUsage() const { return m_gpuUsage; }
    QString gpuLabel() const { return QStringLiteral("Motor 3D mais ocupado"); }
    QVariantList history() const { return m_history; }

    Q_INVOKABLE void refresh();

signals:
    void metricsChanged();

private slots:
    void sample();

private:
    void sampleCpu();
    void sampleMemory();
    void sampleGpu();

    QTimer m_timer;
    bool m_ready = false;
    bool m_cpuAvailable = false;
    bool m_ramAvailable = false;
    bool m_gpuAvailable = false;
    double m_cpuUsage = 0.0;
    double m_ramUsage = 0.0;
    double m_ramUsedGb = 0.0;
    double m_ramTotalGb = 0.0;
    double m_gpuUsage = 0.0;
    QVariantList m_history;

#ifdef _WIN32
    bool m_hasPreviousCpuTimes = false;
    std::uint64_t m_previousIdle = 0;
    std::uint64_t m_previousKernel = 0;
    std::uint64_t m_previousUser = 0;
    PDH_HQUERY m_gpuQuery = nullptr;
    PDH_HCOUNTER m_gpuCounter = nullptr;
    bool m_gpuCounterReady = false;
#endif
};
