#include "services/data_service.h"
#include "services/diagnostic_log.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLockFile>
#include <QNetworkReply>
#include <QPointer>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTimer>
#include <QUrlQuery>
#include <algorithm>
#include <cmath>
#include <limits>

namespace aiomon::services {
namespace {
constexpr qint64 MaxBody = 1024 * 1024;
QString text(const QJsonValue &v) { return v.isString() ? v.toString().left(256) : v.isDouble() ? QString::number(v.toDouble()) : QString(); }
bool number(const QJsonValue &v, double low, double high)
{ return v.isDouble() && std::isfinite(v.toDouble()) && v.toDouble() >= low && v.toDouble() <= high; }
QDateTime instant(const QJsonValue &v)
{
    const QString value = v.toString();
    static const QRegularExpression offset(QStringLiteral("(?:Z|[+-]\\d{2}:\\d{2})$"));
    if (!offset.match(value).hasMatch()) return {};
    return QDateTime::fromString(value, Qt::ISODate).toUTC();
}
QJsonObject condition(const QJsonObject &part)
{
    const auto c = part.value(QStringLiteral("condition")).toObject();
    const auto w = part.value(QStringLiteral("wind")).toObject();
    const auto d = w.value(QStringLiteral("direction")).toObject();
    QJsonObject result{{QStringLiteral("text"), text(c.value(QStringLiteral("text")))},
        {QStringLiteral("icon"), text(c.value(QStringLiteral("code")))},
        {QStringLiteral("wind"), text(d.value(QStringLiteral("compass"))).toLower()},
        {QStringLiteral("power"), text(w.value(QStringLiteral("scale")))}};
    const auto humidity = part.value(QStringLiteral("humidity"));
    const auto pop = part.value(QStringLiteral("precipitation")).toObject().value(QStringLiteral("probability"));
    if (number(humidity, 0, 1)) result.insert(QStringLiteral("humidity"), qRound(humidity.toDouble()*100));
    if (number(pop, 0, 1)) result.insert(QStringLiteral("pop"), qRound(pop.toDouble()*100));
    return result;
}
qint64 retryTime(const QByteArray &value, qint64 now)
{
    bool ok = false;
    const auto seconds = value.toLongLong(&ok);
    if (ok && seconds >= 0) return now + qMin(seconds, std::numeric_limits<qint64>::max() - now);
    const auto date = QDateTime::fromString(QString::fromLatin1(value), Qt::RFC2822Date);
    return date.isValid() ? date.toSecsSinceEpoch() : now;
}
bool validCityName(const QString &name)
{
    if (name.trimmed().isEmpty() || name.size() > 128) return false;
    for (const auto ch : name)
        if (ch.category() == QChar::Other_Control || ch.unicode() == 0x2028 || ch.unicode() == 0x2029) return false;
    return true;
}
bool validNormalized(const QString &kind, const QJsonArray &data, int year)
{
    if (kind == QStringLiteral("city"))
        return data.isEmpty() || (data.size() == 1 && data.first().isObject()
            && data.first().toObject().value(QStringLiteral("name")).isString()
            && validCityName(data.first().toObject().value(QStringLiteral("name")).toString()));
    const auto validCondition = [](const QJsonObject &o) {
        for (const auto &key : {QStringLiteral("text"), QStringLiteral("icon"), QStringLiteral("wind"), QStringLiteral("power")})
            if (!o.value(key).isString() || o.value(key).toString().size() > 256) return false;
        for (const auto &key : {QStringLiteral("humidity"), QStringLiteral("pop")})
            if (o.contains(key) && !number(o.value(key), 0, 100)) return false;
        return true;
    };
    QSet<QString> seen;
    const bool timed = kind == QStringLiteral("hourly") || kind == QStringLiteral("current");
    if (data.size() > (kind == QStringLiteral("holiday") ? 366 : kind == QStringLiteral("daily") ? 30 : kind == QStringLiteral("current") ? 1 : 96)) return false;
    for (const auto &v : data) {
        if (!v.isObject()) return false;
        const auto o = v.toObject();
        const auto id = o.value(timed ? QStringLiteral("time") : QStringLiteral("date")).toString();
        if (seen.contains(id)) return false;
        seen.insert(id);
        if (timed) {
            if (!instant(o.value(QStringLiteral("time"))).isValid() || !number(o.value(QStringLiteral("temp")), -150, 100) || !validCondition(o)) return false;
        } else {
            const auto date = QDate::fromString(o.value(QStringLiteral("date")).toString(), Qt::ISODate);
            if (!date.isValid()) return false;
            if (kind == QStringLiteral("holiday")) {
                if (date.year() != year || !o.value(QStringLiteral("holiday")).isBool() || !o.value(QStringLiteral("name")).isString()
                    || o.value(QStringLiteral("name")).toString().size() > 128) return false;
            } else if (!number(o.value(QStringLiteral("min")), -150, 100) || !number(o.value(QStringLiteral("max")), -150, 100)
                || o.value(QStringLiteral("min")).toDouble() > o.value(QStringLiteral("max")).toDouble()
                || !validCondition(o.value(QStringLiteral("day")).toObject()) || !validCondition(o.value(QStringLiteral("night")).toObject())
                || !o.value(QStringLiteral("sunrise")).isString() || !o.value(QStringLiteral("sunset")).isString()
                || o.value(QStringLiteral("sunrise")).toString().size() > 256 || o.value(QStringLiteral("sunset")).toString().size() > 256) return false;
        }
    }
    return true;
}
bool validState(const QJsonObject &state, const QString &kind, const QString &identity, int year)
{
    return state.isEmpty() || (state.value(QStringLiteral("kind")).toString() == kind
        && state.value(QStringLiteral("identity")).toString() == identity
        && state.value(QStringLiteral("data")).isArray()
        && validNormalized(kind, state.value(QStringLiteral("data")).toArray(), year)
        && number(state.value(QStringLiteral("attemptedAt")), 0, 9e15)
        && (!state.contains(QStringLiteral("fetchedAt")) || number(state.value(QStringLiteral("fetchedAt")), 0, 9e15))
        && (!state.contains(QStringLiteral("nextAttempt")) || number(state.value(QStringLiteral("nextAttempt")), 0, 9e15))
        && (!state.contains(QStringLiteral("error")) || (state.value(QStringLiteral("error")).isString()
            && state.value(QStringLiteral("error")).toString().size() <= 512)));
}
} // namespace

void QtHttpClient::get(const QUrl &url, const QByteArray &key, QObject *context, HttpDone done)
{
    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setTransferTimeout(transferTimeoutMs_);
    request.setRawHeader("User-Agent", "Aiomon/0.1 (personal desktop)");
    request.setRawHeader("Accept", "application/json");
    if (!key.isEmpty()) request.setRawHeader("X-QW-Api-Key", key);
    auto *reply = manager_.get(request);
    QObject::connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    reply->setReadBufferSize(MaxBody + 1);
    auto bytes = std::make_shared<QByteArray>();
    auto oversized = std::make_shared<bool>(false);
    const QPointer<QObject> alive(context);
    QObject::connect(context, &QObject::destroyed, reply, &QNetworkReply::abort);
    QObject::connect(reply, &QIODevice::readyRead, reply, [reply, bytes, oversized] {
        bytes->append(reply->readAll());
        if (bytes->size() > MaxBody) { *oversized = true; reply->abort(); }
    });
    QTimer::singleShot(deadlineMs_, reply, &QNetworkReply::abort); // Absolute deadline, even for a trickling response.
    QObject::connect(reply, &QNetworkReply::finished, context, [reply, bytes, oversized, alive, done = std::move(done)] {
        // destroyed() -> abort() may emit finished() synchronously, before Qt
        // disconnects the receiver's remaining connections. QPointer is already
        // cleared at that point; never call a partially-destroyed DataService.
        if (!alive) return;
        if (reply->isOpen()) bytes->append(reply->readAll());
        HttpResult result;
        result.status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        result.retryAfter = reply->rawHeader("Retry-After");
        if (*oversized || bytes->size() > MaxBody) result.error = QStringLiteral("响应超过 1 MiB 上限");
        else if (reply->error() != QNetworkReply::NoError) result.error = QStringLiteral("网络、TLS或HTTP请求失败");
        else result.body = *bytes;
        // Never expose reply->errorString(), response body, URL credentials or auth headers.
        done(std::move(result));
    });
}

QJsonObject JsonStore::read(const QString &path, QString *error) const
{
    error->clear();
    QFile file(path);
    if (!file.exists()) return {};
    if (!file.open(QIODevice::ReadOnly) || file.size() > MaxBody) { *error = QStringLiteral("缓存不可读或超出上限，已保留原文件"); return {}; }
    const auto document = QJsonDocument::fromJson(file.readAll());
    if (!document.isObject() || document.object().value(QStringLiteral("schemaVersion")).toDouble() != 1) {
        *error = QStringLiteral("缓存损坏或版本较新，已保留原文件；请备份后移走该缓存"); return {};
    }
    return document.object();
}

bool JsonStore::write(const QString &path, const QJsonObject &object, QString *error) const
{
    error->clear();
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) { *error = QStringLiteral("无法创建缓存目录"); return false; }
    const auto bytes = QJsonDocument(object).toJson(QJsonDocument::Compact);
    QSaveFile file(path);
    if (bytes.size() > MaxBody || !file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) {
        *error = QStringLiteral("缓存原子保存失败"); return false;
    }
    return true; // Caller owns the endpoint lock across the entire request.
}

QJsonArray parseDaily(const QJsonObject &response, const QTimeZone &zone, QString *error)
{
    error->clear();
    const auto days = response.value(QStringLiteral("days")).toArray();
    QJsonArray result;
    QSet<QDate> dates;
    if (days.size() < 3 || days.size() > 30) *error = QStringLiteral("三日预报不完整");
    for (const auto &value : days) {
        const auto day = value.toObject();
        const auto start = instant(day.value(QStringLiteral("forecastStartTime")));
        const auto max = day.value(QStringLiteral("temperatureMax")).toObject(), min = day.value(QStringLiteral("temperatureMin")).toObject();
        const auto date = start.toTimeZone(zone).date();
        if (!start.isValid() || dates.contains(date) || !number(max.value(QStringLiteral("value")), -150, 100)
            || !number(min.value(QStringLiteral("value")), -150, 100) || min.value(QStringLiteral("value")).toDouble() > max.value(QStringLiteral("value")).toDouble()
            || max.value(QStringLiteral("unit")).toString() != QStringLiteral("°C") || min.value(QStringLiteral("unit")).toString() != QStringLiteral("°C")) {
            *error = QStringLiteral("三日预报日期、温度或单位无效"); break;
        }
        const auto daytimeRaw = day.value(QStringLiteral("daytime")).toObject(), nightRaw = day.value(QStringLiteral("nighttime")).toObject();
        const auto daytime = condition(daytimeRaw), night = condition(nightRaw);
        for (const auto &part : {daytimeRaw, nightRaw}) {
            for (const auto &fraction : {part.value(QStringLiteral("humidity")), part.value(QStringLiteral("precipitation")).toObject().value(QStringLiteral("probability"))})
                if (!fraction.isUndefined() && !number(fraction, 0, 1)) *error = QStringLiteral("昼夜预报比例无效");
        }
        if (daytime.value(QStringLiteral("text")).toString().isEmpty() || night.value(QStringLiteral("text")).toString().isEmpty()) {
            *error = QStringLiteral("缺少昼夜天气"); break;
        }
        const auto astro = day.value(QStringLiteral("astro")).toObject();
        dates.insert(date);
        result.append(QJsonObject{{QStringLiteral("date"), date.toString(Qt::ISODate)},
            {QStringLiteral("max"), max.value(QStringLiteral("value"))}, {QStringLiteral("min"), min.value(QStringLiteral("value"))},
            {QStringLiteral("day"), daytime}, {QStringLiteral("night"), night},
            {QStringLiteral("sunrise"), text(astro.value(QStringLiteral("sunrise")))},
            {QStringLiteral("sunset"), text(astro.value(QStringLiteral("sunset")))}});
    }
    return error->isEmpty() ? result : QJsonArray();
}

QJsonArray parseHourly(const QJsonObject &response, QString *error)
{
    error->clear();
    const auto hours = response.value(QStringLiteral("hours")).toArray();
    QMap<qint64, QJsonObject> sorted;
    if (hours.isEmpty() || hours.size() > 240) *error = QStringLiteral("小时预报为空或过多");
    for (const auto &value : hours) {
        const auto h = value.toObject();
        const auto time = instant(h.value(QStringLiteral("forecastTime")));
        const auto temp = h.value(QStringLiteral("temperature")).toObject();
        const auto humidity = h.value(QStringLiteral("humidity")), pop = h.value(QStringLiteral("precipitation")).toObject().value(QStringLiteral("probability"));
        if (!time.isValid() || !number(temp.value(QStringLiteral("value")), -150, 100) || temp.value(QStringLiteral("unit")).toString() != QStringLiteral("°C")
            || (!humidity.isUndefined() && !number(humidity, 0, 1)) || (!pop.isUndefined() && !number(pop, 0, 1))) {
            *error = QStringLiteral("小时预报时间、温度或比例无效"); break;
        }
        auto item = condition(h);
        item.insert(QStringLiteral("time"), time.toString(Qt::ISODate));
        item.insert(QStringLiteral("temp"), temp.value(QStringLiteral("value")));
        sorted.insert(time.toSecsSinceEpoch(), item);
    }
    QJsonArray result;
    for (const auto &item : sorted) result.append(item);
    return error->isEmpty() ? result : QJsonArray();
}

QJsonArray parseCurrent(const QJsonObject &response, QString *error)
{
    auto current = response;
    current.insert(QStringLiteral("forecastTime"), response.value(QStringLiteral("validTime")));
    const auto result = parseHourly({{QStringLiteral("hours"), QJsonArray{current}}}, error);
    if (!error->isEmpty() || condition(response).value(QStringLiteral("text")).toString().isEmpty()) {
        *error = QStringLiteral("当前天气时间、温度、单位或天气状况无效");
        return {};
    }
    return result;
}

QJsonArray parseCityLookup(const QJsonObject &response, QString *error)
{
    error->clear();
    const auto locations = response.value(QStringLiteral("location")).toArray();
    if (response.value(QStringLiteral("code")).toString() != QStringLiteral("200") || locations.isEmpty() || locations.size() > 20) {
        *error = QStringLiteral("地名查询未找到匹配位置或 API 返回错误");
        return {};
    }
    const auto location = locations.first().toObject();
    const auto name = location.value(QStringLiteral("name")).toString().trimmed();
    const auto city = location.value(QStringLiteral("adm2")).toString().trimmed();
    if (!validCityName(name) || (!city.isEmpty() && !validCityName(city))) {
        *error = QStringLiteral("地名查询返回的名称无效");
        return {};
    }
    const auto displayName = city.isEmpty() || name.startsWith(city) ? name : city + name;
    if (!validCityName(displayName)) {
        *error = QStringLiteral("地名查询返回的名称过长");
        return {};
    }
    return {QJsonObject{{QStringLiteral("name"), displayName}}};
}

QVector<core::HolidayEntry> parseHolidays(const QJsonObject &response, int year, QString *error)
{
    error->clear();
    const auto object = response.value(QStringLiteral("holiday")).toObject();
    QVector<core::HolidayEntry> result;
    if (response.value(QStringLiteral("code")).toInt(-1) != 0 || object.isEmpty() || object.size() > 366)
        *error = QStringLiteral("该年假期未公布或服务返回无效");
    for (auto it = object.begin(); it != object.end(); ++it) {
        const auto item = it.value().toObject();
        const auto date = QDate::fromString(QString::number(year) + QLatin1Char('-') + it.key(), Qt::ISODate);
        if (!date.isValid() || date.year() != year || !item.value(QStringLiteral("holiday")).isBool()
            || !item.value(QStringLiteral("name")).isString()) { *error = QStringLiteral("年度假期条目无效"); break; }
        result.append({date, item.value(QStringLiteral("holiday")).toBool() ? core::HolidayKind::Holiday : core::HolidayKind::Workday,
            item.value(QStringLiteral("name")).toString().left(128)});
    }
    return error->isEmpty() ? result : QVector<core::HolidayEntry>();
}

QString iconGlyph(const QString &code)
{
    static const QStringList codes = QStringLiteral("100 101 102 103 104 150 151 152 153 300 301 302 303 304 305 306 307 308 309 310 311 312 313 314 315 316 317 318 350 351 399 400 401 402 403 404 405 406 407 408 409 410 456 457 499 500 501 502 503 504 507 508 509 510 511 512 513 514 515 800 801 802 803 804 805 806 807 900 901 999").split(QLatin1Char(' '));
    const auto index = codes.indexOf(code);
    return index < 0 ? QStringLiteral("—") : QString(QChar(static_cast<char16_t>(61697 + index)));
}

QString windArrow(const QString &compass)
{
    static const QStringList codes = QStringLiteral("n nne ne ene e ese se sse s ssw sw wsw w wnw nw nnw").split(QLatin1Char(' '));
    static const QStringList arrows = QStringLiteral("↓ ↓ ↙ ← ← ← ↖ ↑ ↑ ↑ ↗ → → → ↘ ↓").split(QLatin1Char(' '));
    const auto index = codes.indexOf(compass.toLower());
    return index < 0 ? (compass == QStringLiteral("none") || compass == QStringLiteral("vrb") ? QStringLiteral("·") : QStringLiteral("—")) : arrows[index];
}

DataService::DataService(const AppPaths &paths, HttpClient *http, QObject *parent, Now now, const JsonStore *store)
    : QObject(parent), paths_(paths), http_(http), store_(store ? store : &defaultStore_), now_(std::move(now)) {}

void DataService::configure(const AppConfig &config, const Credentials &credentials)
{
    config_ = config;
    credentials_ = credentials;
    auto publicConfig = QJsonObject{{QStringLiteral("lat"), config.latitude}, {QStringLiteral("lon"), config.longitude},
        {QStringLiteral("zone"), config.timeZone}, {QStringLiteral("host"), config.qWeatherHost}, {QStringLiteral("revision"), credentials.revision}};
    const auto identity = QString::fromLatin1(QCryptographicHash::hash(QJsonDocument(publicConfig).toJson(QJsonDocument::Compact), QCryptographicHash::Sha256).toHex());
    if (identity_ != identity) {
        identity_ = identity; ++generation_; daily_ = {}; hourly_ = {}; current_ = {}; states_.clear();
        cityName_.clear(); cityLookupBusy_ = false;
        QString error;
        const auto state = store_->read(statePath(QStringLiteral("city"), 0), &error);
        if (error.isEmpty() && validState(state, QStringLiteral("city"), identity_, 0)) {
            states_.insert(QStringLiteral("city"), state);
            const auto data = state.value(QStringLiteral("data")).toArray();
            if (!data.isEmpty()) cityName_ = data.first().toObject().value(QStringLiteral("name")).toString();
        } else {
            states_[QStringLiteral("city")] = {{QStringLiteral("error"), error.isEmpty()
                ? QStringLiteral("地名缓存身份或数据结构错误，原文件保留") : error}};
        }
    }
}

QString DataService::statePath(const QString &kind, int year) const
{
    return paths_.cacheDir + QLatin1Char('/') + (kind == QStringLiteral("holiday")
        ? QStringLiteral("holiday-%1.json").arg(year) : kind + QLatin1Char('-') + identity_ + QStringLiteral(".json"));
}

void DataService::publish(const QString &kind, int year, const QJsonObject &state)
{
    states_.insert(kind, state);
    const auto data = state.value(QStringLiteral("data")).toArray();
    if (kind == QStringLiteral("daily")) daily_ = data;
    else if (kind == QStringLiteral("city")) cityName_ = data.isEmpty() ? QString() : data.first().toObject().value(QStringLiteral("name")).toString();
    else if (kind == QStringLiteral("current")) current_ = data.isEmpty() ? QJsonObject() : data.first().toObject();
    else if (kind == QStringLiteral("hourly")) {
        QMap<qint64, QJsonObject> sorted;
        const auto zone = QTimeZone(config_.timeZone.toUtf8());
        for (const auto &v : data) {
            const auto item = v.toObject(); const auto time = instant(item.value(QStringLiteral("time")));
            if (time.toTimeZone(zone).date() >= now_().toTimeZone(zone).date() && time <= now_().addDays(3))
                sorted.insert(time.toSecsSinceEpoch(), item);
        }
        hourly_ = {};
        for (const auto &item : sorted) hourly_.append(item);
    }
    else if (!data.isEmpty()) {
        knownYears_.insert(year);
        holidays_.erase(std::remove_if(holidays_.begin(), holidays_.end(), [year](const auto &h) { return h.date.year() == year; }), holidays_.end());
        for (const auto &v : data) {
            const auto h = v.toObject();
            const auto date = QDate::fromString(h.value(QStringLiteral("date")).toString(), Qt::ISODate);
            if (date.isValid() && date.year() == year) holidays_.append({date, h.value(QStringLiteral("holiday")).toBool()
                ? core::HolidayKind::Holiday : core::HolidayKind::Workday, h.value(QStringLiteral("name")).toString()});
        }
    }
    emit changed();
}

void DataService::refresh(int year, bool force)
{
    if (!validateConfig(config_).isEmpty()) return;
    // One refresh batch at a time; repeated clicks join already-running requests.
    if (force) for (const auto &kind : inFlight_) if (kind != QStringLiteral("city")) return;
    // Adjacent grid years may use already-downloaded data, never extra requests.
    for (const int adjacent : {year - 1, year + 1}) {
        if (!core::Calendar::isSupportedYear(adjacent) || knownYears_.contains(adjacent)) continue;
        QString error;
        const auto cached = store_->read(statePath(QStringLiteral("holiday"), adjacent), &error);
        if (error.isEmpty() && cached.value(QStringLiteral("kind")).toString() == QStringLiteral("holiday")
            && cached.value(QStringLiteral("identity")).toString() == QString::number(adjacent)
            && cached.value(QStringLiteral("data")).isArray() && validNormalized(QStringLiteral("holiday"), cached.value(QStringLiteral("data")).toArray(), adjacent))
            publish(QStringLiteral("holiday"), adjacent, cached);
    }
    request(QStringLiteral("holiday"), year, force);
    request(QStringLiteral("daily"), year, force);
    request(QStringLiteral("hourly"), year, force);
    request(QStringLiteral("current"), year, force);
    if (!pending_) emit settled();
}

void DataService::request(const QString &kind, int year, bool force)
{
    const bool holiday = kind == QStringLiteral("holiday");
    const bool city = kind == QStringLiteral("city");
    if (holiday && !core::Calendar::isSupportedYear(year)) return;
    const auto requestKey = holiday ? kind + QString::number(year) : kind;
    if (inFlight_.contains(requestKey)) return;
    const auto fail = [this, &kind, force](const QString &message) {
        states_[kind].insert(QStringLiteral("error"), message);
        emit changed();
        if (force) emit requestFailed(kind, message);
    };
    QString error;
    const QString path = statePath(kind, year);
    auto state = store_->read(path, &error);
    if (!error.isEmpty()) { fail(error); return; }
    if (!validState(state, kind, holiday ? QString::number(year) : identity_, year)) {
        fail(QStringLiteral("缓存身份或数据结构错误，原文件保留")); return;
    }
    publish(kind, year, state);
    if (!holiday && (credentials_.key.isEmpty() || config_.qWeatherHost.isEmpty())) {
        if (force) fail(QStringLiteral("请先在设置中配置 Host 和 API Key"));
        return;
    }
    if (!holiday && !validApiKey(credentials_.key)) {
        if (force) fail(QStringLiteral("API Key 格式无效，请检查设置"));
        return;
    }
    if (holiday && !force && !state.value(QStringLiteral("data")).toArray().isEmpty()) return;
    if (!QDir().mkpath(paths_.cacheDir)) { fail(QStringLiteral("无法创建缓存目录，未发送请求")); return; }
    // Endpoint-wide lock and attempt ledger survive city/key changes and concurrent CLI/GUI.
    const QString ledgerPath = paths_.cacheDir + QLatin1Char('/') + kind + (holiday ? QString::number(year) : QString()) + QStringLiteral("-attempt.json");
    auto lock = std::make_shared<QLockFile>(ledgerPath + QStringLiteral(".lock"));
    if (!lock->tryLock(0)) { fail(QStringLiteral("另一进程正在更新，请稍后重试")); return; }
    const auto ledger = store_->read(ledgerPath, &error);
    if (!ledger.isEmpty() && (!number(ledger.value(QStringLiteral("nextAttempt")), 0, 9e15)
        || !number(ledger.value(QStringLiteral("attemptedAt")), 0, 9e15)
        || ledger.value(QStringLiteral("nextAttempt")).toDouble() < ledger.value(QStringLiteral("attemptedAt")).toDouble()
        || (ledger.contains(QStringLiteral("retryAfter")) && !number(ledger.value(QStringLiteral("retryAfter")), 0, 9e15))))
        error = QStringLiteral("限流记录无效，已保留；拒绝请求以免绕过限流");
    if (!error.isEmpty()) { fail(error); return; }
    const qint64 now = now_().toSecsSinceEpoch(), interval = holiday ? 86400 : city ? 0 : 3600;
    const qint64 next = ledger.value(QStringLiteral("nextAttempt")).toInteger();
    if (next > now && (!force || ledger.value(QStringLiteral("retryAfter")).toInteger() > now)) {
        states_[kind].insert(QStringLiteral("nextAttempt"), next);
        if (force) fail(QStringLiteral("服务器要求等待，请在 %1 后重试")
            .arg(QDateTime::fromSecsSinceEpoch(ledger.value(QStringLiteral("retryAfter")).toInteger()).toLocalTime()
                .toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"))));
        else emit changed();
        return;
    }
    QJsonObject updatedLedger{{QStringLiteral("schemaVersion"), 1}, {QStringLiteral("attemptedAt"), now},
        {QStringLiteral("nextAttempt"), now + interval}};
    if (!store_->write(ledgerPath, updatedLedger, &error)) { fail(error); return; }
    state.insert(QStringLiteral("schemaVersion"), 1);
    state.insert(QStringLiteral("kind"), kind);
    state.insert(QStringLiteral("identity"), holiday ? QString::number(year) : identity_);
    if (!state.contains(QStringLiteral("data"))) state.insert(QStringLiteral("data"), QJsonArray());
    state.insert(QStringLiteral("attemptedAt"), now);
    state.insert(QStringLiteral("nextAttempt"), now + interval);
    if (!store_->write(path, state, &error)) { fail(error); return; }
    const int generation = generation_;
    const auto zone = QTimeZone(config_.timeZone.toUtf8());
    QUrl url;
    if (holiday) url = QUrl(QStringLiteral("https://timor.tech/api/holiday/year/%1/").arg(year));
    else if (city) {
        url = QUrl(QStringLiteral("https://%1/geo/v2/city/lookup").arg(config_.qWeatherHost));
        QUrlQuery query;
        query.addQueryItem(QStringLiteral("location"), QString::number(config_.longitude, 'f', 2)
            + QLatin1Char(',') + QString::number(config_.latitude, 'f', 2));
        query.addQueryItem(QStringLiteral("number"), QStringLiteral("1"));
        query.addQueryItem(QStringLiteral("lang"), QStringLiteral("zh"));
        url.setQuery(query);
    } else {
        url = QUrl(QStringLiteral("https://%1/weather/v1/%2/%3/%4").arg(config_.qWeatherHost, kind,
            QString::number(config_.latitude, 'f', 2), QString::number(config_.longitude, 'f', 2)));
        QUrlQuery query;
        if (kind != QStringLiteral("current"))
            query.addQueryItem(kind == QStringLiteral("daily") ? QStringLiteral("days") : QStringLiteral("hours"), kind == QStringLiteral("daily") ? QStringLiteral("3") : QStringLiteral("24"));
        query.addQueryItem(QStringLiteral("localTime"), QStringLiteral("true"));
        query.addQueryItem(QStringLiteral("lang"), QStringLiteral("zh")); url.setQuery(query);
    }
    ++pending_;
    inFlight_.insert(requestKey);
    const auto endpoint = holiday ? LogEndpoint::Holiday : city ? LogEndpoint::City : kind == QStringLiteral("daily") ? LogEndpoint::Daily
        : kind == QStringLiteral("current") ? LogEndpoint::Current : LogEndpoint::Hourly;
    appendDiagnostic(paths_.logFile, LogEvent::RequestStarted, endpoint);
    states_[kind] = state;
    if (city) { cityLookupBusy_ = true; emit changed(); }
    http_->get(url, holiday ? QByteArray() : credentials_.key.toUtf8(), this,
        [this, lock, state, updatedLedger, ledgerPath, path, kind, requestKey, year, generation, zone, holiday, city, endpoint](HttpResult response) mutable {
        QString error = response.error.isEmpty() ? QString() : QStringLiteral("网络、TLS 或传输失败（可能超时或响应超限）");
        const qint64 now = now_().toSecsSinceEpoch();
        const auto retry = retryTime(response.retryAfter, now);
        updatedLedger.insert(QStringLiteral("nextAttempt"), qMax(updatedLedger.value(QStringLiteral("nextAttempt")).toInteger(), retry));
        updatedLedger.insert(QStringLiteral("retryAfter"), retry);
        state.insert(QStringLiteral("nextAttempt"), updatedLedger.value(QStringLiteral("nextAttempt")));
        QJsonArray data;
        if (response.status == 0) error = QStringLiteral("无法连接远端服务或请求超时，请检查网络");
        else if (response.status != 200) error = QStringLiteral("HTTP %1，请检查网络、额度或 API 权限").arg(response.status);
        if (response.body.size() > MaxBody) error = QStringLiteral("响应超过上限");
        const auto document = QJsonDocument::fromJson(response.body);
        if (error.isEmpty() && !document.isObject()) error = QStringLiteral("响应不是有效JSON对象");
        const auto object = document.object();
        if (error.isEmpty()) {
            if (kind == QStringLiteral("daily")) data = parseDaily(object, zone, &error);
            else if (city) data = parseCityLookup(object, &error);
            else if (kind == QStringLiteral("current")) data = parseCurrent(object, &error);
            else if (kind == QStringLiteral("hourly")) {
                const auto fresh = parseHourly(object, &error);
                QMap<qint64, QJsonObject> merged;
                auto merge = [&](const QJsonArray &array) {
                    for (const auto &v : array) {
                        const auto item = v.toObject(); const auto time = instant(item.value(QStringLiteral("time")));
                        if (time.isValid() && time.toTimeZone(zone).date() >= now_().toTimeZone(zone).date()
                            && time <= now_().addDays(3)) merged.insert(time.toSecsSinceEpoch(), item);
                    }
                };
                merge(state.value(QStringLiteral("data")).toArray()); merge(fresh);
                for (auto it = merged.begin(); it != merged.end() && data.size() < 96; ++it) data.append(it.value());
            } else {
                const auto holidays = parseHolidays(object, year, &error);
                for (const auto &h : holidays) data.append(QJsonObject{{QStringLiteral("date"), h.date.toString(Qt::ISODate)},
                    {QStringLiteral("holiday"), h.kind == core::HolidayKind::Holiday}, {QStringLiteral("name"), h.name}});
            }
        }
        if (!error.isEmpty() && retry > now)
            error += QStringLiteral("；服务器要求在 %1 后重试")
                .arg(QDateTime::fromSecsSinceEpoch(retry).toLocalTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")));
        if (error.isEmpty()) {
            state.insert(QStringLiteral("data"), data);
            state.insert(QStringLiteral("fetchedAt"), now);
            state.insert(QStringLiteral("source"), holiday ? QStringLiteral("Timor") : QStringLiteral("QWeather"));
        }
        // No server body or credential-bearing exception text is persisted.
        state.insert(QStringLiteral("error"), error);
        QString storageError;
        if (!store_->write(ledgerPath, updatedLedger, &storageError) || !store_->write(path, state, &storageError))
            state.insert(QStringLiteral("error"), storageError);
        appendDiagnostic(paths_.logFile, !storageError.isEmpty() ? LogEvent::StorageFailed : error.isEmpty()
            ? LogEvent::RequestSucceeded : LogEvent::RequestFailed, endpoint, response.status);
        if (generation == generation_ && city) cityLookupBusy_ = false;
        if (generation == generation_ || holiday) {
            publish(kind, year, state);
            const auto failure = state.value(QStringLiteral("error")).toString();
            if (!failure.isEmpty()) emit requestFailed(kind, failure);
        }
        --pending_;
        inFlight_.remove(requestKey);
        lock->unlock();
        if (!pending_) { emit changed(); emit settled(); }
    });
}

QString DataService::status(const QString &kind) const
{
    if (credentials_.key.isEmpty() || config_.qWeatherHost.isEmpty()) return QStringLiteral("未配置天气");
    const auto state = states_.value(kind);
    const bool empty = kind == QStringLiteral("current") ? current_.isEmpty()
        : (kind == QStringLiteral("hourly") ? hourly_ : daily_).isEmpty();
    if (empty) return busy() ? QStringLiteral("更新中") : kind == QStringLiteral("current") ? QStringLiteral("暂无实况") : QStringLiteral("暂无预报");
    const auto age = state.value(QStringLiteral("fetchedAt")).toInteger();
    return !state.value(QStringLiteral("error")).toString().isEmpty() || now_().toSecsSinceEpoch() < age || now_().toSecsSinceEpoch() - age >= 3600
        ? QStringLiteral("缓存") : QStringLiteral("已更新");
}

void DataService::lookupCity()
{
    if (cityLookupBusy_ || !validateConfig(config_).isEmpty()) return;
    request(QStringLiteral("city"), 0, true);
    if (!pending_) emit settled();
}

QString DataService::cityLookupMessage() const
{
    if (cityLookupBusy_) return QStringLiteral("正在获取地名…");
    if (config_.qWeatherHost.isEmpty() || credentials_.key.isEmpty()) return QStringLiteral("请先配置 Host 和 API Key");
    const auto state = states_.value(QStringLiteral("city"));
    const auto error = state.value(QStringLiteral("error")).toString();
    if (!error.isEmpty()) return error;
    if (state.value(QStringLiteral("nextAttempt")).toInteger() > now_().toSecsSinceEpoch())
        return QStringLiteral("服务要求稍后重试");
    return cityName_.isEmpty() ? QStringLiteral("未获取地名") : QString();
}

QDateTime DataService::weatherUpdatedAt() const
{
    qint64 latest = 0;
    for (const auto &kind : {QStringLiteral("current"), QStringLiteral("daily"), QStringLiteral("hourly")}) {
        const auto state = states_.value(kind);
        if (!state.value(QStringLiteral("data")).toArray().isEmpty())
            latest = qMax(latest, state.value(QStringLiteral("fetchedAt")).toInteger());
    }
    return latest > 0 ? QDateTime::fromSecsSinceEpoch(latest, QTimeZone::UTC) : QDateTime();
}

QJsonObject DataService::diagnostics() const
{
    QJsonObject result;
    for (auto it = states_.begin(); it != states_.end(); ++it) {
        QJsonObject summary;
        for (const auto &key : {QStringLiteral("kind"), QStringLiteral("attemptedAt"), QStringLiteral("fetchedAt"),
             QStringLiteral("nextAttempt"), QStringLiteral("error"), QStringLiteral("source")})
            if (it.value().contains(key)) summary.insert(key, it.value().value(key));
        summary.insert(QStringLiteral("configured"), it.key() == QStringLiteral("holiday") || (!credentials_.key.isEmpty() && !config_.qWeatherHost.isEmpty()));
        result.insert(it.key(), summary);
    }
    return result;
}
} // namespace aiomon::services
