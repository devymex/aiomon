#include "app/dashboard_controller.h"

#include "core/format.h"
#include "core/calendar.h"
#include "app/system_sampler.h"

#include <QDate>
#include <QDir>

namespace aiomon::app {

namespace {

QString normalizedDiskTarget(QString target)
{
    target = QDir::fromNativeSeparators(target.trimmed());
    if (target.size() == 2 && target[1] == QLatin1Char(':'))
        target += QLatin1Char('/');
    return target;
}

QStringList normalizedDiskTargets(const QStringList &targets)
{
    QStringList result;
    for (const auto &target : targets) {
        const QString normalized = normalizedDiskTarget(target);
        if (!normalized.isEmpty() && !result.contains(normalized, Qt::CaseInsensitive))
            result.append(normalized);
    }
    result.sort(Qt::CaseInsensitive);
    return result;
}

} // namespace

DashboardController::DashboardController(const QString &cityName, QObject *parent, SystemSampler::Factory factory, bool demoMode, services::DataService::Now now)
    : QObject(parent), cityName_(cityName), demoMode_(demoMode), nowProvider_(std::move(now))
{
    qRegisterMetaType<platform::SystemSnapshot>();
    auto *sampler = new SystemSampler(std::move(factory));
    sampler->moveToThread(&samplingThread_);
    connect(&samplingThread_, &QThread::started, sampler, &SystemSampler::start);
    connect(&samplingThread_, &QThread::finished, sampler, &QObject::deleteLater);
    connect(this, &DashboardController::diskSelected, sampler, &SystemSampler::selectDisk);
    connect(this, &DashboardController::networkSelected, sampler, &SystemSampler::selectNetwork);
    connect(sampler, &SystemSampler::sampled, this, [this](const platform::SystemSnapshot &snapshot) {
        applySnapshot(snapshot);
        emit changed();
    });
    samplingThread_.start();
    connect(&timer_, &QTimer::timeout, this, &DashboardController::refresh);
    timer_.setInterval(1000);
    timer_.start();
    goToday();
    refresh();
    rebuildWeather();
}

DashboardController::~DashboardController()
{
    timer_.stop();
    samplingThread_.quit();
    samplingThread_.wait();
}

void DashboardController::refresh()
{
    updateClock();
    if (now_.toSecsSinceEpoch() / 60 != weatherMinute_) {
        weatherMinute_ = now_.toSecsSinceEpoch() / 60;
        rebuildWeather();
    }
    emit changed();
}

void DashboardController::updateClock()
{
    now_ = nowProvider_().toLocalTime();
    timeText_ = now_.toString(QStringLiteral("HH\nmm:ss"));
    dateText_ = now_.toString(QStringLiteral("yyyy 年 M 月 d 日  dddd"));
    if (today_ != now_.date()) {
        today_ = now_.date();
        if (followingToday_) {
            selected_ = today_;
            month_ = QDate(today_.year(), today_.month(), 1);
        }
        rebuildCalendar();
    }
}

void DashboardController::setPanelScale(double scale)
{
    if (!qIsFinite(scale) || scale < 0.75 || scale > 2.0 || qFuzzyCompare(scale, panelScale_))
        return;
    panelScale_ = scale;
    emit panelScaleChanged();
}

void DashboardController::setBackgroundOpacity(double opacity)
{
    if (!qIsFinite(opacity))
        return;
    const double clamped = qBound(0.0, opacity, 1.0);
    if (qFuzzyCompare(config_.backgroundOpacity, clamped))
        return;
    config_.backgroundOpacity = clamped;
    emit settingsChanged();
    emit changed();
}

void DashboardController::moveMonth(int delta)
{
    const QDate next = core::Calendar::shiftMonth(month_, delta);
    if (!next.isValid())
        return;
    month_ = next;
    selected_ = next;
    followingToday_ = false;
    rebuildCalendar();
    checkUpdates();
}

void DashboardController::goToday()
{
    today_ = nowProvider_().toLocalTime().date();
    month_ = QDate(today_.year(), today_.month(), 1);
    selected_ = today_;
    followingToday_ = true;
    rebuildCalendar();
    checkUpdates();
}

void DashboardController::pickDay(int index)
{
    const auto grid = core::Calendar::buildGrid(month_);
    if (index < 0 || index >= grid.size() || !core::Calendar::isSupportedYear(grid[index].date.year()))
        return;
    selected_ = grid[index].date;
    month_ = QDate(selected_.year(), selected_.month(), 1);
    followingToday_ = selected_ == today_;
    rebuildCalendar();
    checkUpdates();
}

void DashboardController::rebuildCalendar()
{
    days_.clear();
    for (const auto &cell : core::Calendar::buildGrid(month_, data_ ? data_->holidays() : QVector<core::HolidayEntry>())) {
        days_.append(QVariantMap{{QStringLiteral("day"), cell.date.day()},
            {QStringLiteral("current"), cell.currentMonth},
            {QStringLiteral("today"), cell.date == today_},
            {QStringLiteral("selected"), cell.date == selected_},
            {QStringLiteral("weekend"), cell.kind == core::HolidayKind::Weekend || cell.kind == core::HolidayKind::Holiday},
            {QStringLiteral("mark"), cell.kind == core::HolidayKind::Holiday ? QStringLiteral("休") : cell.kind == core::HolidayKind::Workday ? QStringLiteral("班") : QString()},
            {QStringLiteral("tooltip"), cell.date.toString(Qt::ISODate) + QStringLiteral("\n")
                + core::Calendar::holidayDescription(cell, data_ && data_->yearKnown(cell.date.year()))}});
    }
    emit calendarChanged();
}

void DashboardController::applySnapshot(const platform::SystemSnapshot &snapshot)
{
    const auto sortedDiskTargets = normalizedDiskTargets(snapshot.diskTargets);
    const bool targetsChanged = diskTargets_ != sortedDiskTargets || interfaces_ != snapshot.networkInterfaces;
    diskTargets_ = sortedDiskTargets;
    interfaces_ = snapshot.networkInterfaces;
    if (targetsChanged)
        emit settingsChanged();
    const auto append = [](QVariantList &history, bool valid, double value) {
        history.append(valid ? QVariant(value) : QVariant());
        while (history.size() > 120) history.removeFirst();
    };
    const QString diskTarget = normalizedDiskTarget(snapshot.disk.target);
    if (diskTarget_ != diskTarget) { diskReadHistory_.clear(); diskWriteHistory_.clear(); diskTarget_ = diskTarget; }
    if (networkTarget_ != snapshot.network.interfaceName) { rxHistory_.clear(); txHistory_.clear(); networkTarget_ = snapshot.network.interfaceName; }
    const double memoryPercent = snapshot.memory.totalBytes ? 100.0 * snapshot.memory.usedBytes / snapshot.memory.totalBytes : 0;
    const double diskPercent = snapshot.disk.totalBytes ? 100.0 * snapshot.disk.usedBytes / snapshot.disk.totalBytes : 0;
    append(cpuHistory_, snapshot.cpu.status.valid, snapshot.cpu.usagePercent);
    append(memoryHistory_, snapshot.memory.status.valid, memoryPercent);
    append(diskReadHistory_, snapshot.disk.throughputStatus.valid, snapshot.disk.readBytesPerSecond);
    append(diskWriteHistory_, snapshot.disk.throughputStatus.valid, snapshot.disk.writeBytesPerSecond);
    append(rxHistory_, snapshot.network.status.valid, snapshot.network.receiveBytesPerSecond);
    append(txHistory_, snapshot.network.status.valid, snapshot.network.transmitBytesPerSecond);
    const auto diskRate = [](qulonglong bytesPerSecond) {
        return core::formatRate(bytesPerSecond).replace(QStringLiteral(".0 "), QStringLiteral(" "));
    };
    metrics_ = {{QStringLiteral("cpuHistory"), cpuHistory_}, {QStringLiteral("memoryHistory"), memoryHistory_},
        {QStringLiteral("diskReadHistory"), diskReadHistory_}, {QStringLiteral("diskWriteHistory"), diskWriteHistory_},
        {QStringLiteral("rxHistory"), rxHistory_}, {QStringLiteral("txHistory"), txHistory_},
        {QStringLiteral("cpuPercent"), snapshot.cpu.status.valid ? snapshot.cpu.usagePercent : -1},
        {QStringLiteral("memoryPercent"), snapshot.memory.status.valid ? memoryPercent : -1},
        {QStringLiteral("diskPercent"), snapshot.disk.status.valid ? diskPercent : -1},
        {QStringLiteral("diskLabel"), diskTarget}, {QStringLiteral("diskTargets"), diskTargets_},
        {QStringLiteral("ip"), snapshot.network.address.isEmpty() ? QStringLiteral("—") : snapshot.network.address},
        {QStringLiteral("diskReadRate"), snapshot.disk.throughputStatus.valid ? diskRate(snapshot.disk.readBytesPerSecond) : QStringLiteral("—")},
        {QStringLiteral("diskWriteRate"), snapshot.disk.throughputStatus.valid ? diskRate(snapshot.disk.writeBytesPerSecond) : QStringLiteral("—")},
        {QStringLiteral("memoryHint"), snapshot.memory.status.valid
            ? QStringLiteral("已使用 %1\n剩余 %2\n页面缓存 %3")
                  .arg(core::formatBytes(snapshot.memory.usedBytes),
                       core::formatBytes(snapshot.memory.totalBytes - snapshot.memory.usedBytes),
                       core::formatBytes(snapshot.memory.cachedBytes))
            : QString()},
        {QStringLiteral("diskError"), snapshot.disk.status.error + QLatin1Char(' ') + snapshot.disk.throughputStatus.error},
        {QStringLiteral("networkError"), snapshot.network.interfaceName + QLatin1Char(' ') + snapshot.network.status.error},
        {QStringLiteral("cpuError"), snapshot.cpu.status.error}, {QStringLiteral("memoryError"), snapshot.memory.status.error}};
    cpuText_ = snapshot.cpu.status.valid ? core::formatPercent(snapshot.cpu.usagePercent)
                                         : QStringLiteral("—");
    memoryText_ = snapshot.memory.status.valid
        ? QStringLiteral("%1 / %2  ·  %3")
              .arg(core::formatBytes(snapshot.memory.usedBytes), core::formatBytes(snapshot.memory.totalBytes),
                   core::formatPercent(100.0 * snapshot.memory.usedBytes / snapshot.memory.totalBytes))
        : QStringLiteral("—");
    diskText_ = snapshot.disk.status.valid
        ? QStringLiteral("%1 / %2  ·  %3")
              .arg(core::formatBytes(snapshot.disk.usedBytes), core::formatBytes(snapshot.disk.totalBytes),
                   core::formatPercent(100.0 * snapshot.disk.usedBytes / snapshot.disk.totalBytes))
        : QStringLiteral("—");
    if (snapshot.network.status.valid) {
        networkText_ = QStringLiteral("↓ %1   ↑ %2")
                           .arg(core::formatRate(snapshot.network.receiveBytesPerSecond),
                                core::formatRate(snapshot.network.transmitBytesPerSecond));
    } else {
        networkText_ = QStringLiteral("—");
    }
}

void DashboardController::setAlwaysOnTop(bool enabled)
{
    if (alwaysOnTop_ == enabled)
        return;
    alwaysOnTop_ = enabled;
    emit alwaysOnTopChanged();
    emit changed();
}

void DashboardController::requestQuit()
{
    emit quitRequested();
}

void DashboardController::startWindowMove()
{
    emit moveRequested();
}

} // namespace aiomon::app

