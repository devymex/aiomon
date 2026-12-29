#pragma once
#include "platform/system_collector.h"
#include "services/data_service.h"
#include <QJsonDocument>
#include <QTimer>
#include <cmath>

namespace aiomon::app {
class DemoCollector final : public platform::SystemCollector {
public:
    platform::SystemSnapshot sample() override
    {
        platform::SystemSnapshot s;
        s.sampledAt = QDateTime::currentDateTimeUtc(); s.elapsedMs = 1000;
        s.cpu = {{true, {}}, 35.0 + 20.0 * std::sin(index_++ / 7.0)};
        s.memory = {{true, {}}, 6ULL << 30, 16ULL << 30};
        s.disk = {{true, {}}, QStringLiteral("DEMO"), 128ULL << 30, 512ULL << 30, qulonglong(index_%9) << 20, 1ULL << 20, {true, {}}};
        s.network = {{true, {}}, QStringLiteral("DEMO"), QStringLiteral("192.0.2.1"), qulonglong(index_%7) << 17, 1ULL << 15};
        s.diskTargets = {QStringLiteral("DEMO")}; s.networkInterfaces = {QStringLiteral("DEMO")};
        return s;
    }
private:
    int index_ = 0;
};

// No QNetworkAccessManager exists in this transport. Demo cannot contact a supplier.
class DemoHttp final : public services::HttpClient {
public:
    explicit DemoHttp(services::DataService::Now now = [] { return QDateTime::currentDateTimeUtc(); })
        : now_(std::move(now)) {}
    void get(const QUrl &url, const QByteArray &, QObject *context, services::HttpDone done) override
    {
        QJsonObject response;
        const auto now = now_().toTimeZone(QTimeZone("Asia/Shanghai"));
        const auto condition = [] {
            return QJsonObject{{"condition", QJsonObject{{"text", "演示：晴"}, {"code", 100}}},
                {"wind", QJsonObject{{"scale", "2-3"}, {"direction", QJsonObject{{"compass", "sw"}}}}},
                {"humidity", 0.5}, {"precipitation", QJsonObject{{"probability", 0.1}}}};
        };
        if (url.host() == QStringLiteral("timor.tech")) {
            response = {{"code", 0}, {"holiday", QJsonObject{{"01-01", QJsonObject{{"holiday", true}, {"name", "演示假期（非正式安排）"}}}}}};
        } else if (url.path() == QStringLiteral("/geo/v2/city/lookup")) {
            response = {{"code", "200"}, {"location", QJsonArray{QJsonObject{{"name", "海淀"}, {"adm2", "北京"}}}}};
        } else if (url.path().contains(QStringLiteral("/daily/"))) {
            QJsonArray days;
            for (int i = 0; i < 3; ++i) days.append(QJsonObject{
                {"forecastStartTime", QDateTime(now.date().addDays(i), QTime(0, 0), now.timeZone()).toString(Qt::ISODate)},
                {"temperatureMin", QJsonObject{{"value", 5 + i}, {"unit", "°C"}}},
                {"temperatureMax", QJsonObject{{"value", 16 + i}, {"unit", "°C"}}},
                {"daytime", condition()}, {"nighttime", condition()}, {"astro", QJsonObject{{"sunrise", "07:00"}, {"sunset", "17:00"}}}});
            response = {{"days", days}};
        } else if (url.path().contains(QStringLiteral("/current/"))) {
            response = condition();
            response.insert("validTime", now.toString(Qt::ISODate));
            response.insert("temperature", QJsonObject{{"value", 13}, {"unit", "°C"}});
        } else {
            QJsonArray hours;
            for (int i = 0; i < 24; ++i) {
                if (i == 8 || i == 10) continue; // Visible missing segment, never interpolated.
                auto hour = condition();
                hour.insert("forecastTime", QDateTime(now.date(), QTime(i, 0), now.timeZone()).toString(Qt::ISODate));
                hour.insert("temperature", QJsonObject{{"value", 12 + 5 * std::sin(i / 4.0)}, {"unit", "°C"}});
                hours.append(hour);
            }
            response = {{"hours", hours}};
        }
        QTimer::singleShot(0, context, [done = std::move(done), response] { done({200, QJsonDocument(response).toJson(), {}, {}}); });
    }
private:
    services::DataService::Now now_;
};
} // namespace aiomon::app
