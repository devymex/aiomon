#include "app/dashboard_controller.h"
#include "core/wind_icon.h"
#include <QJsonDocument>
#include <QUuid>
#include <QTimeZone>

namespace aiomon::app {
void DashboardController::initialize(const services::AppPaths &paths, const services::AppConfig &config, services::HttpClient *http)
{
    paths_ = paths; config_ = config;
    credentials_ = services::readCredentials(paths.credentialsFile, &settingsMessage_);
    credentialReadFailed_ = !settingsMessage_.isEmpty();
    setPanelScale(config.scale); setAlwaysOnTop(config.alwaysOnTop);
    if (!http) { http_ = std::make_unique<services::QtHttpClient>(); http = http_.get(); }
    data_ = std::make_unique<services::DataService>(paths_, http, nullptr, nowProvider_);
    data_->configure(config_, credentials_);
    connect(data_.get(), &services::DataService::changed, this, [this] { rebuildCalendar(); rebuildWeather(); });
    connect(data_.get(), &services::DataService::requestFailed, this, [this](const QString &kind, const QString &message) {
        const QString label = kind == QStringLiteral("holiday") ? QStringLiteral("节假日")
            : kind == QStringLiteral("daily") ? QStringLiteral("三日预报")
            : kind == QStringLiteral("hourly") ? QStringLiteral("小时预报")
            : kind == QStringLiteral("city") ? QStringLiteral("地名查询") : QStringLiteral("当前天气");
        const auto failure = label + QStringLiteral("：") + message;
        if (!pendingDataErrors_.contains(failure)) pendingDataErrors_.append(failure);
    });
    connect(data_.get(), &services::DataService::settled, this, [this] {
        // Defer even synchronous transports so a refresh batch reports once, after all endpoints settle.
        QTimer::singleShot(0, this, [this] {
            if (data_->busy() || pendingDataErrors_.isEmpty()) return;
            const auto message = pendingDataErrors_.join(QLatin1Char('\n'));
            pendingDataErrors_.clear();
            emit dataError(message);
        });
    });
    connect(&refreshTimer_, &QTimer::timeout, this, &DashboardController::checkUpdates);
    refreshTimer_.start(60000);
    emit diskSelected(config.monitorDrive); emit networkSelected(config.networkInterface);
    checkUpdates();
    if (demoMode_) lookupCity(true); // Synthetic GeoAPI response, never a network request.
    emit settingsChanged();
}

services::AppConfig DashboardController::configuration() const
{
    auto result = config_; result.scale = panelScale_; result.alwaysOnTop = alwaysOnTop_; return result;
}

QVariantMap DashboardController::settings() const
{
    auto result = services::toJson(configuration()).toVariantMap();
    result.remove(QStringLiteral("cityName")); // Legacy configuration is not a user-editable display name.
    result.insert(QStringLiteral("keyConfigured"), !credentials_.key.isEmpty());
    result.insert(QStringLiteral("credentialId"), credentials_.revision);
    result.insert(QStringLiteral("diskTargets"), diskTargets_);
    result.insert(QStringLiteral("interfaces"), interfaces_);
    return result;
}

bool DashboardController::applySettings(const QVariantMap &values, const QString &key, bool clearKey)
{
    if (demoMode_) { settingsMessage_ = QStringLiteral("演示模式不保存真实设置或凭据"); emit settingsChanged(); return false; }
    auto next = configuration();
    bool a = false, b = false, c = false;
    next.latitude = values.value(QStringLiteral("latitude")).toString().toDouble(&a);
    next.longitude = values.value(QStringLiteral("longitude")).toString().toDouble(&b);
    next.backgroundOpacity = values.value(QStringLiteral("backgroundOpacity")).toDouble(&c);
    next.timeZone = values.value(QStringLiteral("timeZone")).toString().trimmed();
    next.qWeatherHost = values.value(QStringLiteral("qWeatherHost")).toString().trimmed().toLower();
    if (values.contains(QStringLiteral("monitorDrive")))
        next.monitorDrive = values.value(QStringLiteral("monitorDrive")).toString().trimmed();
    next.networkInterface = values.value(QStringLiteral("networkInterface")).toString().trimmed();
    settingsMessage_ = services::validateConfig(next);
    if (!a || !b || !c) settingsMessage_ = QStringLiteral("经纬度和透明度必须为数字");
    if (!services::validApiKey(key)) settingsMessage_ = QStringLiteral("API Key 含有非法字符");
    if (credentialReadFailed_ && key.isEmpty() && !clearKey) settingsMessage_ = QStringLiteral("原凭据读取失败；请显式输入新 Key 或勾选清除，不会自动覆盖");
    if (!settingsMessage_.isEmpty()) { emit settingsChanged(); return false; }
    auto credential = credentials_;
    const QString nextKey = clearKey ? QString() : key.isEmpty() ? credential.key : key;
    if (credential.key != nextKey || credentialReadFailed_) {
        credential.key = nextKey;
        credential.revision = QUuid::createUuid().toString(QUuid::WithoutBraces);
        if (!services::writeCredentials(paths_.credentialsFile, credential, &settingsMessage_)) { emit settingsChanged(); return false; }
        credentials_ = credential;
        credentialReadFailed_ = false;
        pendingDataErrors_.clear();
        if (data_) data_->configure(config_, credentials_);
    }
    if (!services::writeConfig(paths_.configFile, next, &settingsMessage_)) {
        settingsMessage_ += QStringLiteral("；普通设置未应用。若本次更改 Key，凭据已单独安全保存。");
        emit settingsChanged(); rebuildWeather(); return false;
    }
    if (config_.latitude != next.latitude || config_.longitude != next.longitude
        || config_.timeZone != next.timeZone || config_.qWeatherHost != next.qWeatherHost) pendingDataErrors_.clear();
    config_ = next;
    emit diskSelected(config_.monitorDrive); emit networkSelected(config_.networkInterface);
    if (data_) { data_->configure(config_, credentials_); checkUpdates(); }
    settingsMessage_ = QStringLiteral("已保存并应用；Key 留空保持原值。自动更新每小时一次，点击更新时间立即请求。");
    emit settingsChanged(); rebuildWeather(); return true;
}

void DashboardController::nextDisk()
{
    if (diskTargets_.isEmpty()) return;
    qsizetype current = -1;
    for (qsizetype i = 0; i < diskTargets_.size(); ++i) {
        if (QString::compare(diskTargets_[i], diskTarget_, Qt::CaseInsensitive) == 0) {
            current = i;
            break;
        }
    }
    const qsizetype index = (current + 1) % diskTargets_.size();
    const QString target = diskTargets_[index];
    if (QString::compare(config_.monitorDrive, target, Qt::CaseInsensitive) == 0
        && QString::compare(diskTarget_, target, Qt::CaseInsensitive) == 0)
        return;
    config_.monitorDrive = target;
    diskTarget_ = target;
    metrics_.insert(QStringLiteral("diskLabel"), target);
    if (!paths_.configFile.isEmpty()) {
        QString error;
        if (!services::writeConfig(paths_.configFile, config_, &error))
            settingsMessage_ = QStringLiteral("磁盘已切换，但配置保存失败：") + error;
        else
            settingsMessage_ = QStringLiteral("已切换到 %1").arg(target);
    }
    emit diskSelected(target);
    emit settingsChanged();
    emit changed();
}

void DashboardController::checkUpdates() { if (data_) data_->refresh(month_.year()); }
void DashboardController::refreshData() { if (data_) data_->refresh(month_.year(), true); }
void DashboardController::lookupCity(bool onlyIfMissing)
{
    if (data_ && (!onlyIfMissing || data_->cityName().isEmpty())) data_->lookupCity();
}
bool DashboardController::cityLookupBusy() const { return data_ && data_->cityLookupBusy(); }
QString DashboardController::cityLookupMessage() const
{
    return data_ ? data_->cityLookupMessage() : QStringLiteral("未获取地名");
}
QString DashboardController::weatherStatus() const { return data_ ? data_->status() : QStringLiteral("未配置天气"); }
QString DashboardController::serviceDetails() const
{
    if (!data_) return QStringLiteral("离线测试模式");
    return QString::fromUtf8(QJsonDocument(data_->diagnostics()).toJson(QJsonDocument::Indented));
}
double DashboardController::cityHour() const
{
    const auto time = nowProvider_().toTimeZone(QTimeZone(config_.timeZone.toUtf8())).time();
    return time.hour() + time.minute() / 60.0;
}

void DashboardController::rebuildWeather()
{
    if (data_) cityName_ = data_->cityName().isEmpty() ? QStringLiteral("—") : data_->cityName();
    const auto zone = QTimeZone(config_.timeZone.toUtf8());
    const auto today = nowProvider_().toTimeZone(zone).date();
    forecasts_.clear(); hours_.clear();
    const auto details = [](const QJsonObject &p) {
        QString value = p.value(QStringLiteral("text")).toString() + QStringLiteral("  风向 %1 / %2级").arg(p.value(QStringLiteral("wind")).toString(), p.value(QStringLiteral("power")).toString());
        if (p.contains(QStringLiteral("humidity"))) value += QStringLiteral("  湿度 %1%").arg(p.value(QStringLiteral("humidity")).toInt());
        if (p.contains(QStringLiteral("pop"))) value += QStringLiteral("  降水概率 %1%").arg(p.value(QStringLiteral("pop")).toInt());
        return value;
    };
    const auto setWind = [](QVariantMap &item, const QJsonObject &condition) {
        const auto power = condition.value(QStringLiteral("power")).toString();
        const auto cell = core::windIconCell(condition.value(QStringLiteral("wind")).toString(), power);
        item.insert(QStringLiteral("power"), power.isEmpty() ? QStringLiteral("—") : power);
        item.insert(QStringLiteral("windColumn"), cell.column);
        item.insert(QStringLiteral("windRow"), cell.row);
    };
    const auto updated = data_ ? data_->weatherUpdatedAt() : QDateTime();
    weatherUpdatedText_ = updated.isValid()
        ? updated.toTimeZone(zone).toString(QStringLiteral("yy年MM月dd日 HH:mm:ss 更新"))
        : QStringLiteral("尚未更新");
    currentWeather_ = {{QStringLiteral("temperature"), QStringLiteral("—")}, {QStringLiteral("glyph"), QStringLiteral("—")},
        {QStringLiteral("tooltip"), data_ ? data_->status(QStringLiteral("current")) : QStringLiteral("暂无实况")}};
    setWind(currentWeather_, {});
    if (data_ && !data_->current().isEmpty()) {
        const auto current = data_->current();
        const auto validAt = QDateTime::fromString(current.value(QStringLiteral("time")).toString(), Qt::ISODate).toTimeZone(zone);
        currentWeather_ = {{QStringLiteral("temperature"), QStringLiteral("%1°").arg(qRound(current.value(QStringLiteral("temp")).toDouble()))},
            {QStringLiteral("glyph"), services::iconGlyph(current.value(QStringLiteral("icon")).toString())},
            {QStringLiteral("tooltip"), QStringLiteral("当前天气 · 数据时间 ") + validAt.toString(Qt::ISODate)
                + QLatin1Char('\n') + details(current)}};
        setWind(currentWeather_, current);
    }
    for (int i = 0; i < 3; ++i) {
        const auto date = today.addDays(i);
        QVariantMap item{{QStringLiteral("temperature"), QStringLiteral("—")}, {QStringLiteral("glyph"), QStringLiteral("—")},
            {QStringLiteral("tooltip"), date.toString(Qt::ISODate) + QStringLiteral("\n暂无该日预报")}};
        setWind(item, {});
        if (data_) for (const auto &v : data_->daily()) {
            const auto d = v.toObject();
            if (d.value(QStringLiteral("date")).toString() != date.toString(Qt::ISODate)) continue;
            const auto day = d.value(QStringLiteral("day")).toObject(), night = d.value(QStringLiteral("night")).toObject();
            item.insert(QStringLiteral("temperature"), QStringLiteral("%1° / %2°").arg(qRound(d.value(QStringLiteral("min")).toDouble())).arg(qRound(d.value(QStringLiteral("max")).toDouble())));
            item.insert(QStringLiteral("glyph"), services::iconGlyph(day.value(QStringLiteral("icon")).toString()));
            setWind(item, day);
            item.insert(QStringLiteral("tooltip"), date.toString(Qt::ISODate) + QStringLiteral("\n白天 ") + details(day)
                + QStringLiteral("\n夜间 ") + details(night) + QStringLiteral("\n日出 ") + d.value(QStringLiteral("sunrise")).toString()
                + QStringLiteral("\n日落 ") + d.value(QStringLiteral("sunset")).toString());
        }
        forecasts_.append(item);
    }
    for (int i = 0; i < 12; ++i) {
        QVariantMap slot{{QStringLiteral("valid"), false}, {QStringLiteral("temp"), 0}, {QStringLiteral("glyph"), QStringLiteral("—")},
            {QStringLiteral("tooltip"), QStringLiteral("未缓存该时段预报")}};
        setWind(slot, {});
        QStringList tips;
        if (data_) for (const auto &v : data_->hourly()) {
            const auto h = v.toObject();
            const auto time = QDateTime::fromString(h.value(QStringLiteral("time")).toString(), Qt::ISODate).toTimeZone(zone);
            if (time.date() != today || time.time().hour() != i*2 || time.time().minute() != 0) continue;
            tips.append(time.toString(Qt::ISODate) + QStringLiteral("  %1°C\n").arg(h.value(QStringLiteral("temp")).toDouble()) + details(h));
            // Earlier absolute instant wins for a repeated DST wall hour; tooltip retains both.
            if (!slot.value(QStringLiteral("valid")).toBool()) {
                slot.insert(QStringLiteral("valid"), true); slot.insert(QStringLiteral("temp"), h.value(QStringLiteral("temp")).toDouble());
                slot.insert(QStringLiteral("glyph"), services::iconGlyph(h.value(QStringLiteral("icon")).toString()));
                setWind(slot, h);
            }
        }
        if (!tips.isEmpty()) slot.insert(QStringLiteral("tooltip"), tips.join(QStringLiteral("\n另一预报时刻：\n")));
        hours_.append(slot);
    }
    emit weatherChanged();
}
} // namespace aiomon::app
