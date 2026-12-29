#include "platform/platform_factory.h"

#include <QFile>
#include <QFileInfo>
#include <QElapsedTimer>
#include <QRegularExpression>
#include <QStorageInfo>
#include <QStringList>
#include <limits>
#include <QNetworkInterface>
#include <QDir>
#include "platform/counter_rate.h"
#include "platform/linux/proc_parsers.h"
#include <sys/stat.h>
#include <sys/sysmacros.h>

namespace aiomon::platform {
namespace {

class LinuxSystemCollector final : public SystemCollector {
public:
    void setDiskTarget(const QString &target) override { if (target_ != target) { target_ = target; diskPoll_.invalidate(); } }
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
        if (!diskPoll_.isValid() || diskPoll_.elapsed() >= 60000) {
            sampleDisk(snapshot);
            cachedDisk_ = snapshot.disk;
            diskPoll_.start();
        } else {
            snapshot.disk = cachedDisk_;
        }
        snapshot.diskTargets = diskTargets_;
        sampleDiskRate(snapshot);
        sampleNetwork(snapshot);
        return snapshot;
    }

private:
    static bool readFile(const QString &path, QString *text)
    {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
            return false;
        *text = QString::fromUtf8(file.readAll());
        return true;
    }

    void sampleCpu(SystemSnapshot &snapshot)
    {
        QString text;
        if (!readFile(QStringLiteral("/proc/stat"), &text)) {
            snapshot.cpu.status.error = QStringLiteral("无法读取 /proc/stat");
            return;
        }
        const QString firstLine = text.section(QLatin1Char('\n'), 0, 0);
        const QStringList fields = firstLine.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
        if (fields.size() < 5 || fields[0] != QStringLiteral("cpu")) {
            snapshot.cpu.status.error = QStringLiteral("/proc/stat 格式无效");
            return;
        }
        qint64 total = 0;
        // guest/guest_nice are already included in user/nice; never count them twice.
        for (int i = 1; i < qMin(fields.size(), qsizetype(9)); ++i) {
            bool valid = false;
            const qint64 value = fields[i].toLongLong(&valid);
            if (!valid || value < 0 || value > std::numeric_limits<qint64>::max() - total) {
                snapshot.cpu.status.error = QStringLiteral("/proc/stat 计数无效");
                hasCpuCounters_ = false;
                return;
            }
            total += value;
        }
        const qint64 idle = fields[4].toLongLong() + (fields.size() > 5 ? fields[5].toLongLong() : 0);
        if (hasCpuCounters_ && snapshot.elapsedMs > 0 && snapshot.elapsedMs <= 10000 && total > lastCpuTotal_ && idle >= lastCpuIdle_
            && idle - lastCpuIdle_ <= total - lastCpuTotal_) {
            const qint64 totalDelta = total - lastCpuTotal_;
            snapshot.cpu.usagePercent = 100.0 * (totalDelta - (idle - lastCpuIdle_)) / totalDelta;
            snapshot.cpu.status.valid = true;
        } else {
            snapshot.cpu.status.error = QStringLiteral("采样中");
        }
        lastCpuTotal_ = total;
        lastCpuIdle_ = idle;
        hasCpuCounters_ = true;
    }

    void sampleMemory(SystemSnapshot &snapshot)
    {
        QString text;
        if (!readFile(QStringLiteral("/proc/meminfo"), &text)) {
            snapshot.memory.status.error = QStringLiteral("无法读取 /proc/meminfo");
            return;
        }
        qulonglong total = 0;
        qulonglong available = 0;
        qulonglong cached = 0;
        bool availableFound = false;
        for (const QString &line : text.split(QLatin1Char('\n'))) {
            const QStringList fields = line.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
            if (fields.size() < 2)
                continue;
            bool valid = false;
            const qulonglong kib = fields[1].toULongLong(&valid);
            if (!valid || fields.size() < 3 || fields[2] != QStringLiteral("kB")
                || kib > std::numeric_limits<qulonglong>::max() / 1024ULL)
                continue;
            const qulonglong value = kib * 1024ULL;
            if (fields[0] == QStringLiteral("MemTotal:"))
                total = value;
            else if (fields[0] == QStringLiteral("MemAvailable:")) {
                available = value;
                availableFound = true;
            } else if (fields[0] == QStringLiteral("Cached:"))
                cached = value;
        }
        if (total == 0 || !availableFound || available > total) {
            snapshot.memory.status.error = QStringLiteral("/proc/meminfo 缺少有效内存数据");
            return;
        }
        snapshot.memory.totalBytes = total;
        snapshot.memory.usedBytes = total - available;
        snapshot.memory.cachedBytes = cached;
        snapshot.memory.status.valid = true;
    }

    void sampleDisk(SystemSnapshot &snapshot)
    {
        diskTargets_.clear();
        for (const auto &volume : QStorageInfo::mountedVolumes()) {
            const auto type = volume.fileSystemType();
            const bool virtualVolume = type == "tmpfs" || type == "devtmpfs" || type == "squashfs" || type == "proc" || type == "sysfs";
            if (volume.isValid() && volume.isReady() && volume.bytesTotal() > 0 && QFileInfo(volume.rootPath()).isDir()
                && (volume.rootPath() == QStringLiteral("/") || (!virtualVolume && !volume.isReadOnly()))
                && !volume.rootPath().startsWith(QStringLiteral("/sys")) && !volume.rootPath().startsWith(QStringLiteral("/proc")))
                diskTargets_.append(volume.rootPath());
        }
        const QStorageInfo storage = target_.isEmpty() ? QStorageInfo::root() : QStorageInfo(target_);
        snapshot.disk.target = storage.rootPath();
        if (!target_.isEmpty() && !diskTargets_.contains(QDir::cleanPath(target_))) {
            snapshot.disk.target = target_;
            snapshot.disk.status.error = QStringLiteral("所选挂载点不存在或不是独立挂载点"); return;
        }
        if (!storage.isValid() || !storage.isReady() || storage.bytesTotal() <= 0
            || storage.bytesFree() < 0 || storage.bytesFree() > storage.bytesTotal()) {
            snapshot.disk.status.error = QStringLiteral("根文件系统不可用");
            snapshot.disk.throughputStatus.error = QStringLiteral("无法确认块设备映射");
            return;
        }
        snapshot.disk.totalBytes = static_cast<qulonglong>(storage.bytesTotal());
        snapshot.disk.usedBytes = snapshot.disk.totalBytes - static_cast<qulonglong>(storage.bytesFree());
        snapshot.disk.status.valid = true;
    }

    void sampleDiskRate(SystemSnapshot &snapshot)
    {
        snapshot.disk.throughputStatus = {false, QStringLiteral("挂载点无法映射到唯一块设备或采样中")};
        struct stat info{};
        if (!snapshot.disk.status.valid || ::stat(QFile::encodeName(snapshot.disk.target).constData(), &info) != 0) {
            read_.reset(); write_.reset(); return;
        }
        const QString device = QStringLiteral("/sys/dev/block/%1:%2").arg(major(info.st_dev)).arg(minor(info.st_dev));
        const QString canonical = QFileInfo(device).canonicalFilePath();
        if (canonical.isEmpty() || !QDir(canonical + QStringLiteral("/slaves")).entryList(QDir::Dirs | QDir::NoDotAndDotDot).isEmpty()) {
            read_.reset(); write_.reset(); return; // Do not sum stacked/shared devices.
        }
        QString text;
        if (!readFile(canonical + QStringLiteral("/stat"), &text)) { read_.reset(); write_.reset(); return; }
        const auto fields = text.simplified().split(QLatin1Char(' '));
        bool okRead = false, okWrite = false;
        const auto sectorsRead = fields.value(2).toULongLong(&okRead);
        const auto sectorsWrite = fields.value(6).toULongLong(&okWrite);
        if (!okRead || !okWrite || sectorsRead > std::numeric_limits<qulonglong>::max()/512
            || sectorsWrite > std::numeric_limits<qulonglong>::max()/512) { read_.reset(); write_.reset(); return; }
        const auto r = read_.update(canonical, sectorsRead * 512, snapshot.elapsedMs);
        const auto w = write_.update(canonical, sectorsWrite * 512, snapshot.elapsedMs);
        if (r && w) {
            snapshot.disk.readBytesPerSecond = *r; snapshot.disk.writeBytesPerSecond = *w;
            snapshot.disk.throughputStatus = {true, {}};
        }
    }

    void sampleNetwork(SystemSnapshot &snapshot)
    {
        QString v4, v6, text;
        readFile(QStringLiteral("/proc/net/route"), &v4);
        readFile(QStringLiteral("/proc/net/ipv6_route"), &v6);
        const auto interfaces = QNetworkInterface::allInterfaces();
        for (const auto &iface : interfaces) {
            if (!(iface.flags() & QNetworkInterface::IsUp) || iface.flags() & QNetworkInterface::IsLoopBack) continue;
            snapshot.networkInterfaces.append(iface.name());
        }
        const QString selected = network_.isEmpty() ? defaultRouteInterface(v4, v6, snapshot.networkInterfaces) : network_;
        QNetworkInterface chosen;
        for (const auto &iface : interfaces) {
            if (!snapshot.networkInterfaces.contains(iface.name())) continue;
            if (iface.name() == selected) chosen = iface;
        }
        snapshot.network.interfaceName = selected;
        for (const auto &entry : chosen.addressEntries()) {
            if (entry.ip().isLoopback() || entry.ip().isLinkLocal()) continue;
            snapshot.network.address = entry.ip().toString();
            if (entry.ip().protocol() == QAbstractSocket::IPv4Protocol) break;
        }
        if (chosen.isValid() && readFile(QStringLiteral("/proc/net/dev"), &text)) {
            for (const auto &line : text.split(QLatin1Char('\n'))) {
                if (line.section(QLatin1Char(':'), 0, 0).trimmed() != selected) continue;
                const auto fields = line.section(QLatin1Char(':'), 1).simplified().split(QLatin1Char(' '));
                bool a = false, b = false;
                const auto received = fields.value(0).toULongLong(&a), sent = fields.value(8).toULongLong(&b);
                if (!a || !b) break;
                const QString identity = selected + QString::number(chosen.index());
                const auto r = rx_.update(identity, received, snapshot.elapsedMs), t = tx_.update(identity, sent, snapshot.elapsedMs);
                if (r && t) {
                    snapshot.network.receiveBytesPerSecond = *r; snapshot.network.transmitBytesPerSecond = *t;
                    snapshot.network.status = {true, {}};
                } else snapshot.network.status.error = QStringLiteral("采样中");
                return;
            }
        }
        rx_.reset(); tx_.reset();
        snapshot.network.status.error = QStringLiteral("没有有效默认路由或所选网卡不可用");
    }

    QElapsedTimer elapsed_;
    QElapsedTimer diskPoll_;
    DiskMetrics cachedDisk_;
    qint64 lastCpuTotal_ = 0;
    qint64 lastCpuIdle_ = 0;
    bool hasCpuCounters_ = false;
    QString target_, network_;
    QStringList diskTargets_;
    CounterRate read_, write_, rx_, tx_;
};

} // namespace

std::unique_ptr<SystemCollector> createSystemCollector()
{
    return std::make_unique<LinuxSystemCollector>();
}

} // namespace aiomon::platform

