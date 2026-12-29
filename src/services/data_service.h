#pragma once

#include "services/app_paths.h"
#include "services/config.h"
#include "services/credentials.h"
#include "core/calendar.h"
#include <QDateTime>
#include <QJsonArray>
#include <QNetworkAccessManager>
#include <QObject>
#include <QUrl>
#include <QTimeZone>
#include <QSet>
#include <QMap>
#include <functional>
#include <memory>

namespace aiomon::services {

struct HttpResult { int status = 0; QByteArray body; QByteArray retryAfter; QString error; };
using HttpDone = std::function<void(HttpResult)>;
class HttpClient {
public:
    virtual ~HttpClient() = default;
    virtual void get(const QUrl &url, const QByteArray &key, QObject *context, HttpDone done) = 0;
};
class QtHttpClient final : public HttpClient {
public:
    explicit QtHttpClient(int transferTimeoutMs = 20000, int deadlineMs = 22000)
        : transferTimeoutMs_(transferTimeoutMs), deadlineMs_(deadlineMs) {}
    void get(const QUrl &url, const QByteArray &key, QObject *context, HttpDone done) override;
private:
    QNetworkAccessManager manager_;
    int transferTimeoutMs_, deadlineMs_;
};
class JsonStore {
public:
    virtual ~JsonStore() = default;
    virtual QJsonObject read(const QString &path, QString *error) const;
    virtual bool write(const QString &path, const QJsonObject &object, QString *error) const;
};

// Normalized, bounded data. Instants retain UTC identity, not ambiguous local wall time.
QJsonArray parseDaily(const QJsonObject &response, const QTimeZone &zone, QString *error);
QJsonArray parseHourly(const QJsonObject &response, QString *error);
QJsonArray parseCurrent(const QJsonObject &response, QString *error);
QJsonArray parseCityLookup(const QJsonObject &response, QString *error);
QVector<core::HolidayEntry> parseHolidays(const QJsonObject &response, int year, QString *error);
QString iconGlyph(const QString &code);
QString windArrow(const QString &compass);

class DataService final : public QObject {
    Q_OBJECT
public:
    using Now = std::function<QDateTime()>;
    DataService(const AppPaths &paths, HttpClient *http, QObject *parent = nullptr,
        Now now = [] { return QDateTime::currentDateTimeUtc(); }, const JsonStore *store = nullptr);
    void configure(const AppConfig &config, const Credentials &credentials);
    void refresh(int year, bool force = false);
    void lookupCity();
    QString cityName() const { return cityName_; }
    bool cityLookupBusy() const { return cityLookupBusy_; }
    QString cityLookupMessage() const;
    QJsonArray daily() const { return daily_; }
    QJsonArray hourly() const { return hourly_; }
    QJsonObject current() const { return current_; }
    QDateTime weatherUpdatedAt() const;
    QVector<core::HolidayEntry> holidays() const { return holidays_; }
    bool yearKnown(int year) const { return knownYears_.contains(year); }
    QString status(const QString &kind = QStringLiteral("daily")) const;
    QJsonObject diagnostics() const;
    bool busy() const { return pending_ != 0; }
    QDateTime now() const { return now_(); }
signals:
    void changed();
    void settled();
    void requestFailed(const QString &kind, const QString &message);
private:
    void request(const QString &kind, int year, bool force);
    QString statePath(const QString &kind, int year) const;
    void publish(const QString &kind, int year, const QJsonObject &state);
    AppPaths paths_;
    AppConfig config_;
    Credentials credentials_;
    HttpClient *http_;
    JsonStore defaultStore_;
    const JsonStore *store_;
    Now now_;
    QString identity_;
    int generation_ = 0;
    int pending_ = 0;
    QJsonArray daily_, hourly_;
    QJsonObject current_;
    QString cityName_;
    bool cityLookupBusy_ = false;
    QVector<core::HolidayEntry> holidays_;
    QSet<int> knownYears_;
    QMap<QString, QJsonObject> states_;
    QSet<QString> inFlight_;
};
} // namespace aiomon::services
