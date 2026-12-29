#include "platform/platform_factory.h"

#include <QElapsedTimer>
#include <QStorageInfo>
#include <QNetworkInterface>
#include <QDir>
#include <limits>
#include <cmath>
#include "platform/counter_rate.h"

#define NOMINMAX
#include <winsock2.h>
#include <windows.h>
#include <netioapi.h>
#include <iphlpapi.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <psapi.h>

namespace aiomon::platform {
namespace {

qulonglong fileTimeValue(const FILETIME &value)
{
    ULARGE_INTEGER result;
    result.LowPart = value.dwLowDateTime;
    result.HighPart = value.dwHighDateTime;
    return result.QuadPart;
}

class WindowsSystemCollector final : public SystemCollector {
public:
    ~WindowsSystemCollector() override { if (diskQuery_) PdhCloseQuery(diskQuery_); }
    void setDiskTarget(const QString &target) override
    {
        QString normalized = QDir::fromNativeSeparators(target);
        if (normalized.size() == 2 && normalized[1] == QLatin1Char(':')) normalized += QLatin1Char('/');
        if (QString::compare(target_, normalized, Qt::CaseInsensitive) == 0) return;
        target_ = normalized;
        if (diskQuery_) PdhCloseQuery(diskQuery_);
        diskQuery_ = nullptr;
    }
    void setNetworkInterface(const QString &name) override { network_ = name; }
    SystemSnapshot sample() override
    {
        const QDateTime now = QDateTime::currentDateTimeUtc();
        SystemSnapshot snapshot;
        snapshot.sampledAt = now;
        if (elapsed_.isValid())
            snapshot.elapsedMs = elapsed_.restart();
        else
            elapsed_.start();
        sampleCpu(snapshot);
        sampleMemory(snapshot);
        refreshDiskTargets();
        // Retry capacity queries each sample so a temporarily unavailable drive
        // recovers without waiting for a minute or switching away and back.
        sampleDisk(snapshot);
        snapshot.diskTargets = diskTargets_;
        sampleDiskRate(snapshot);
        sampleNetwork(snapshot);
        return snapshot;
    }

private:
    void refreshDiskTargets()
    {
        QStringList roots;
        const DWORD logicalDrives = GetLogicalDrives();
        for (int i = 0; i < 26; ++i) {
            if (logicalDrives & (DWORD(1) << i))
                roots.append(QString(QChar('A' + i)) + QStringLiteral(":/"));
        }
        for (const auto &drive : QDir::drives())
            roots.append(drive.absoluteFilePath());
        for (const auto &volume : QStorageInfo::mountedVolumes())
            roots.append(volume.rootPath());

        diskTargets_.clear();
        for (const auto &root : roots) {
            const QStorageInfo volume(root);
            const QString nativeRoot = QDir::toNativeSeparators(root);
            const UINT driveType = GetDriveTypeW(reinterpret_cast<LPCWSTR>(nativeRoot.utf16()));
            const bool logicalDrive = driveType == DRIVE_FIXED || driveType == DRIVE_REMOVABLE
                || driveType == DRIVE_REMOTE || driveType == DRIVE_RAMDISK;
            const bool usableVolume = volume.isValid() && volume.isReady() && volume.bytesTotal() > 0;
            if (logicalDrive || usableVolume) {
                QString target = volume.isValid() && !volume.rootPath().isEmpty() ? volume.rootPath() : root;
                target = QDir::fromNativeSeparators(target);
                if (target.size() == 2 && target[1] == QLatin1Char(':'))
                    target += QLatin1Char('/');
                if (!diskTargets_.contains(target, Qt::CaseInsensitive))
                    diskTargets_.append(target);
            }
        }
        diskTargets_.sort(Qt::CaseInsensitive);
    }

    void sampleCpu(SystemSnapshot &snapshot)
    {
        FILETIME idle{}, kernel{}, user{};
        if (!GetSystemTimes(&idle, &kernel, &user)) {
            snapshot.cpu.status.error = QStringLiteral("GetSystemTimes 失败");
            return;
        }
        const qulonglong idleValue = fileTimeValue(idle);
        const qulonglong totalValue = fileTimeValue(kernel) + fileTimeValue(user);
        if (hasCpuCounters_ && snapshot.elapsedMs > 0 && snapshot.elapsedMs <= 10000 && totalValue > lastCpuTotal_ && idleValue >= lastCpuIdle_
            && idleValue - lastCpuIdle_ <= totalValue - lastCpuTotal_) {
            const qulonglong totalDelta = totalValue - lastCpuTotal_;
            snapshot.cpu.usagePercent = 100.0 * (totalDelta - (idleValue - lastCpuIdle_)) / totalDelta;
            snapshot.cpu.status.valid = true;
        } else {
            snapshot.cpu.status.error = QStringLiteral("采样中");
        }
        lastCpuTotal_ = totalValue;
        lastCpuIdle_ = idleValue;
        hasCpuCounters_ = true;
    }

    void sampleMemory(SystemSnapshot &snapshot)
    {
        MEMORYSTATUSEX memory{};
        memory.dwLength = sizeof(memory);
        if (!GlobalMemoryStatusEx(&memory) || memory.ullTotalPhys == 0) {
            snapshot.memory.status.error = QStringLiteral("GlobalMemoryStatusEx 失败");
            return;
        }
        snapshot.memory.totalBytes = memory.ullTotalPhys;
        snapshot.memory.usedBytes = memory.ullTotalPhys - memory.ullAvailPhys;
        PERFORMANCE_INFORMATION performance{};
        performance.cb = sizeof(performance);
        if (GetPerformanceInfo(&performance, sizeof(performance)))
            snapshot.memory.cachedBytes = static_cast<qulonglong>(performance.SystemCache) * performance.PageSize;
        snapshot.memory.status.valid = true;
    }

    void sampleDisk(SystemSnapshot &snapshot)
    {
        const QString target = target_.isEmpty() ? QStorageInfo::root().rootPath() : target_;
        snapshot.disk.target = target;
        bool selectedTargetFound = target_.isEmpty();
        for (const auto &candidate : diskTargets_) {
            if (QString::compare(QDir::fromNativeSeparators(candidate), target_, Qt::CaseInsensitive) == 0) {
                selectedTargetFound = true;
                break;
            }
        }
        if (!selectedTargetFound) {
            snapshot.disk.target = target_;
            snapshot.disk.status.error = QStringLiteral("所选卷不存在或不可用"); return;
        }
        QString nativeTarget = QDir::toNativeSeparators(target);
        if (nativeTarget.size() == 2 && nativeTarget[1] == QLatin1Char(':'))
            nativeTarget += QLatin1Char('\\');
        ULARGE_INTEGER freeBytes{}, totalBytes{}, totalFreeBytes{};
        const bool nativeOk = GetDiskFreeSpaceExW(reinterpret_cast<LPCWSTR>(nativeTarget.utf16()), &freeBytes, &totalBytes, &totalFreeBytes);
        const DWORD nativeError = nativeOk ? ERROR_INVALID_DATA : GetLastError();
        if (!nativeOk || totalBytes.QuadPart == 0 || freeBytes.QuadPart > totalBytes.QuadPart) {
            // Keep a Qt fallback for unusual redirectors/volume providers that
            // reject the Win32 query but are still exposed as a ready volume.
            const QStorageInfo storage(nativeTarget);
            if (storage.isValid() && storage.isReady() && storage.bytesTotal() > 0
                && storage.bytesFree() >= 0 && storage.bytesFree() <= storage.bytesTotal()) {
                totalBytes.QuadPart = static_cast<ULONGLONG>(storage.bytesTotal());
                freeBytes.QuadPart = static_cast<ULONGLONG>(storage.bytesFree());
            } else {
                snapshot.disk.status.error = QStringLiteral("系统卷不可用（错误码 %1）").arg(nativeError);
                snapshot.disk.throughputStatus.error = QStringLiteral("系统卷不可用");
                return;
            }
        }
        snapshot.disk.totalBytes = static_cast<qulonglong>(totalBytes.QuadPart);
        snapshot.disk.usedBytes = snapshot.disk.totalBytes - static_cast<qulonglong>(freeBytes.QuadPart);
        snapshot.disk.status.valid = true;
    }

    void sampleDiskRate(SystemSnapshot &snapshot)
    {
        snapshot.disk.throughputStatus = {false, QStringLiteral("采样中")};
        if (!snapshot.disk.status.valid) return;
        const auto counterError = [&snapshot](PDH_STATUS status) {
            snapshot.disk.throughputStatus.error = status == PDH_NO_DATA || status == PDH_CSTATUS_NO_INSTANCE
                ? QStringLiteral("该卷未提供 LogicalDisk 读写计数器")
                : QStringLiteral("卷读写计数器不可用（PDH 0x%1）").arg(static_cast<quint32>(status), 8, 16, QLatin1Char('0'));
        };
        if (snapshot.disk.target.size() != 3 || snapshot.disk.target[1] != QLatin1Char(':')) {
            snapshot.disk.throughputStatus.error = QStringLiteral("该卷非盘符根目录，无法唯一映射 LogicalDisk 计数器"); return;
        }
        if (!diskQuery_) {
            const auto openStatus = PdhOpenQueryW(nullptr, 0, &diskQuery_);
            if (openStatus != ERROR_SUCCESS) { diskQuery_ = nullptr; counterError(openStatus); return; }
            const QString instance = snapshot.disk.target.left(2);
            const QString readPath = QStringLiteral("\\LogicalDisk(%1)\\Disk Read Bytes/sec").arg(instance);
            const QString writePath = QStringLiteral("\\LogicalDisk(%1)\\Disk Write Bytes/sec").arg(instance);
            const auto readStatus = PdhAddEnglishCounterW(diskQuery_, reinterpret_cast<LPCWSTR>(readPath.utf16()), 0, &readCounter_);
            const auto writeStatus = PdhAddEnglishCounterW(diskQuery_, reinterpret_cast<LPCWSTR>(writePath.utf16()), 0, &writeCounter_);
            if (readStatus != ERROR_SUCCESS || writeStatus != ERROR_SUCCESS) {
                PdhCloseQuery(diskQuery_); diskQuery_ = nullptr;
                counterError(readStatus != ERROR_SUCCESS ? readStatus : writeStatus); return;
            }
            const auto collectStatus = PdhCollectQueryData(diskQuery_);
            if (collectStatus != ERROR_SUCCESS) counterError(collectStatus);
            return;
        }
        const auto collectStatus = PdhCollectQueryData(diskQuery_);
        if (collectStatus != ERROR_SUCCESS) { counterError(collectStatus); return; }
        if (snapshot.elapsedMs <= 0 || snapshot.elapsedMs > 10000) return;
        PDH_FMT_COUNTERVALUE read{}, write{};
        const auto readStatus = PdhGetFormattedCounterValue(readCounter_, PDH_FMT_DOUBLE, nullptr, &read);
        const auto writeStatus = PdhGetFormattedCounterValue(writeCounter_, PDH_FMT_DOUBLE, nullptr, &write);
        if (readStatus != ERROR_SUCCESS || writeStatus != ERROR_SUCCESS) {
            counterError(readStatus != ERROR_SUCCESS ? readStatus : writeStatus); return;
        }
        if (read.CStatus > PDH_CSTATUS_NEW_DATA || write.CStatus > PDH_CSTATUS_NEW_DATA) {
            counterError(read.CStatus > PDH_CSTATUS_NEW_DATA ? read.CStatus : write.CStatus); return;
        }
        if (qIsFinite(read.doubleValue) && qIsFinite(write.doubleValue) && read.doubleValue >= 0 && write.doubleValue >= 0
            && read.doubleValue < std::ldexp(1.0, 64) && write.doubleValue < std::ldexp(1.0, 64)) {
            snapshot.disk.readBytesPerSecond = static_cast<qulonglong>(read.doubleValue);
            snapshot.disk.writeBytesPerSecond = static_cast<qulonglong>(write.doubleValue);
            snapshot.disk.throughputStatus = {true, {}};
        } else counterError(PDH_INVALID_DATA);
    }

    void sampleNetwork(SystemSnapshot &snapshot)
    {
        NET_IFINDEX selected = 0;
        quint64 best = std::numeric_limits<quint64>::max();
        PMIB_IPFORWARD_TABLE2 routes = nullptr;
        if (GetIpForwardTable2(AF_UNSPEC, &routes) == NO_ERROR) {
            for (ULONG i = 0; i < routes->NumEntries; ++i) {
                const auto &route = routes->Table[i];
                if (route.DestinationPrefix.PrefixLength != 0) continue;
                MIB_IF_ROW2 row{}; row.InterfaceLuid = route.InterfaceLuid;
                if (GetIfEntry2(&row) != NO_ERROR || row.OperStatus != IfOperStatusUp || row.Type == IF_TYPE_SOFTWARE_LOOPBACK || route.ValidLifetime == 0) continue;
                MIB_IPINTERFACE_ROW iface{};
                InitializeIpInterfaceEntry(&iface);
                iface.Family = route.DestinationPrefix.Prefix.si_family;
                iface.InterfaceLuid = route.InterfaceLuid;
                if (GetIpInterfaceEntry(&iface) != NO_ERROR || !iface.Connected) continue;
                const quint64 metric = quint64(route.Metric) + iface.Metric;
                if (metric < best) { best = metric; selected = route.InterfaceIndex; }
            }
            FreeMibTable(routes);
        }
        bool foundManual = false;
        for (const auto &iface : QNetworkInterface::allInterfaces()) {
            if (!(iface.flags() & QNetworkInterface::IsUp) || iface.flags() & QNetworkInterface::IsLoopBack) continue;
            snapshot.networkInterfaces.append(iface.humanReadableName());
            if (!network_.isEmpty() && (network_ == iface.humanReadableName() || network_ == iface.name())) {
                selected = iface.index(); foundManual = true;
            }
        }
        if (!network_.isEmpty() && !foundManual) selected = 0;
        MIB_IF_ROW2 row{};
        row.InterfaceIndex = selected;
        if (!selected || GetIfEntry2(&row) != NO_ERROR || row.OperStatus != IfOperStatusUp) {
            snapshot.network.status.error = QStringLiteral("没有有效默认路由或所选网卡不可用");
            rx_.reset(); tx_.reset(); return;
        }
        const auto iface = QNetworkInterface::interfaceFromIndex(static_cast<int>(selected));
        snapshot.network.interfaceName = iface.humanReadableName();
        for (const auto &address : iface.addressEntries()) {
            if (address.ip().isNull() || address.ip().isLoopback() || address.ip().isLinkLocal()) continue;
            snapshot.network.address = address.ip().toString();
            if (address.ip().protocol() == QAbstractSocket::IPv4Protocol) break;
        }
        const QString identity = QString::number(row.InterfaceLuid.Value);
        const auto rx = rx_.update(identity, row.InOctets, snapshot.elapsedMs);
        const auto tx = tx_.update(identity, row.OutOctets, snapshot.elapsedMs);
        if (rx && tx) {
            snapshot.network.receiveBytesPerSecond = *rx;
            snapshot.network.transmitBytesPerSecond = *tx;
            snapshot.network.status = {true, {}};
        } else snapshot.network.status.error = QStringLiteral("采样中");
    }

    QElapsedTimer elapsed_;
    qulonglong lastCpuTotal_ = 0;
    qulonglong lastCpuIdle_ = 0;
    bool hasCpuCounters_ = false;
    QString target_, network_;
    QStringList diskTargets_;
    CounterRate rx_, tx_;
    PDH_HQUERY diskQuery_ = nullptr;
    PDH_HCOUNTER readCounter_ = nullptr, writeCounter_ = nullptr;
};

} // namespace

std::unique_ptr<SystemCollector> createSystemCollector()
{
    return std::make_unique<WindowsSystemCollector>();
}

} // namespace aiomon::platform

