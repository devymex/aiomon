#pragma once

#include <QDateTime>
#include <QMetaType>
#include <QString>
#include <QStringList>

namespace aiomon::platform {

struct MetricStatus {
    bool valid = false;
    QString error;
};

struct CpuMetrics {
    MetricStatus status;
    double usagePercent = 0.0;
};

struct MemoryMetrics {
    MetricStatus status;
    qulonglong usedBytes = 0;
    qulonglong totalBytes = 0;
    qulonglong cachedBytes = 0;
};

struct DiskMetrics {
    MetricStatus status;
    QString target;
    qulonglong usedBytes = 0;
    qulonglong totalBytes = 0;
    qulonglong readBytesPerSecond = 0;
    qulonglong writeBytesPerSecond = 0;
    MetricStatus throughputStatus;
};

struct NetworkMetrics {
    MetricStatus status;
    QString interfaceName;
    QString address;
    qulonglong receiveBytesPerSecond = 0;
    qulonglong transmitBytesPerSecond = 0;
};

struct SystemSnapshot {
    QDateTime sampledAt;
    qint64 elapsedMs = 0;
    CpuMetrics cpu;
    MemoryMetrics memory;
    DiskMetrics disk;
    NetworkMetrics network;
    QStringList diskTargets;
    QStringList networkInterfaces;
};

class SystemCollector {
public:
    virtual ~SystemCollector() = default;
    virtual SystemSnapshot sample() = 0;
    virtual void setDiskTarget(const QString &target) { Q_UNUSED(target); }
    virtual void setNetworkInterface(const QString &name) { Q_UNUSED(name); }
};

} // namespace aiomon::platform

Q_DECLARE_METATYPE(aiomon::platform::SystemSnapshot)

