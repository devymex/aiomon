#include "services/data_service.h"
#include "core/wind_icon.h"
#include "platform/counter_rate.h"
#include "platform/linux/proc_parsers.h"
#include "services/diagnostic_log.h"
#include <QTcpServer>
#include <QTcpSocket>
#include <QNetworkProxy>
#include <QLockFile>
#include <QFile>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QUrlQuery>
#include <QtTest>

using namespace aiomon;
namespace {
QJsonObject part()
{
    return {{"condition", QJsonObject{{"code", 100}, {"text", "晴 <b>纯文本</b>"}}},
        {"wind", QJsonObject{{"scale", "3-4"}, {"direction", QJsonObject{{"compass", "sw"}}}}},
        {"humidity", 0.5}, {"precipitation", QJsonObject{{"probability", 0.25}}}};
}
QJsonObject daily()
{
    QJsonArray days;
    for (int i = 0; i < 3; ++i) days.append(QJsonObject{{"forecastStartTime", QStringLiteral("2026-12-%1T00:00:00+08:00").arg(24+i)},
        {"temperatureMax", QJsonObject{{"value", 12}, {"unit", "°C"}}}, {"temperatureMin", QJsonObject{{"value", -3}, {"unit", "°C"}}},
        {"daytime", part()}, {"nighttime", part()}, {"astro", QJsonObject{{"sunrise", "07:00"}, {"sunset", "17:00"}}}});
    return {{"days", days}};
}
QJsonObject hour(const QString &time, double temp = 10)
{
    auto h = part(); h.insert("forecastTime", time); h.insert("temperature", QJsonObject{{"value", temp}, {"unit", "°C"}}); return h;
}
QJsonObject hourly()
{
    return {{"hours", QJsonArray{hour("2026-12-24T02:00:00+08:00"), hour("2026-12-24T04:00:00+08:00")}}};
}
QJsonObject current()
{
    auto result = part();
    result.insert("validTime", "2026-12-24T07:55:00+08:00");
    result.insert("temperature", QJsonObject{{"value", 6}, {"unit", "°C"}});
    return result;
}
QJsonObject holiday()
{
    return {{"code", 0}, {"holiday", QJsonObject{{"10-01", QJsonObject{{"holiday", true}, {"name", "国庆节"}}},
        {"10-10", QJsonObject{{"holiday", false}, {"name", "补班"}}}}}};
}
QJsonObject city(const QString &name = QStringLiteral("海淀"), const QString &parent = QStringLiteral("北京"))
{
    return {{"code", "200"}, {"location", QJsonArray{QJsonObject{{"name", name}, {"adm2", parent}}}}};
}
class FakeHttp : public services::HttpClient {
public:
    struct Call { QUrl url; QByteArray key; services::HttpDone done; };
    QVector<Call> calls;
    void get(const QUrl &url, const QByteArray &key, QObject *, services::HttpDone done) override { calls.append({url, key, std::move(done)}); }
    void finish(int index, const QJsonObject &object, int status = 200, const QByteArray &retry = {})
    {
        auto done = std::move(calls[index].done);
        done({status, QJsonDocument(object).toJson(), retry, {}});
    }
    void succeed(int first = 0) { finish(first, holiday()); finish(first+1, daily()); finish(first+2, hourly()); finish(first+3, current()); }
};
services::AppConfig config()
{
    auto c = services::defaultConfig(); c.qWeatherHost = "fake.re.qweatherapi.com"; return c;
}
}

class ServicesTest final : public QObject {
    Q_OBJECT
private slots:
    void cityLookupParser()
    {
        QString error;
        auto data = services::parseCityLookup(city(), &error);
        QVERIFY(error.isEmpty()); QCOMPARE(data.first().toObject().value("name").toString(), QStringLiteral("北京海淀"));
        data = services::parseCityLookup(city(QStringLiteral("北京")), &error);
        QVERIFY(error.isEmpty()); QCOMPARE(data.first().toObject().value("name").toString(), QStringLiteral("北京"));
        data = services::parseCityLookup(city(QStringLiteral("海淀"), {}), &error);
        QVERIFY(error.isEmpty()); QCOMPARE(data.first().toObject().value("name").toString(), QStringLiteral("海淀"));
        for (const auto &bad : {QJsonObject{}, QJsonObject{{"code", "404"}, {"location", city().value("location")}},
                 QJsonObject{{"code", "200"}, {"location", QJsonArray{}}}, city(QString()),
                 city(QStringLiteral("bad\nname")), city(QString(129, QLatin1Char('a')))}) {
            QVERIFY(services::parseCityLookup(bad, &error).isEmpty()); QVERIFY(!error.isEmpty());
        }
    }
    void cityLookupCacheLimitsAndStaleResults()
    {
        QTemporaryDir dir; const auto paths = services::makeAppPaths(dir.path());
        auto now = QDateTime::fromString("2026-12-24T00:00:00Z", Qt::ISODate);
        FakeHttp http; services::DataService service(paths, &http, nullptr, [&] { return now; });
        auto c = config(); c.longitude = 116.412345; c.latitude = 39.923456;
        const services::Credentials key{"fake-city-lookup", "city-revision"};
        service.configure(c, {}); service.lookupCity();
        QVERIFY(http.calls.isEmpty()); QVERIFY(service.cityLookupMessage().contains(QStringLiteral("Host 和 API Key")));
        service.configure(c, key); service.lookupCity();
        QCOMPARE(http.calls.size(), 1); QVERIFY(service.cityLookupBusy());
        QCOMPARE(http.calls[0].url.scheme(), QStringLiteral("https"));
        QCOMPARE(http.calls[0].url.host(), c.qWeatherHost);
        QCOMPARE(http.calls[0].url.path(), QStringLiteral("/geo/v2/city/lookup"));
        QCOMPARE(QUrlQuery(http.calls[0].url).queryItemValue("location"), QStringLiteral("116.41,39.92"));
        QCOMPARE(QUrlQuery(http.calls[0].url).queryItemValue("number"), QStringLiteral("1"));
        QCOMPARE(QUrlQuery(http.calls[0].url).queryItemValue("lang"), QStringLiteral("zh"));
        QCOMPARE(http.calls[0].key, key.key.toUtf8()); QVERIFY(!http.calls[0].url.toString().contains(key.key));
        service.lookupCity(); QCOMPARE(http.calls.size(), 1); // In-flight requests are coalesced.
        http.finish(0, city()); QVERIFY(!service.cityLookupBusy());
        QCOMPARE(service.cityName(), QStringLiteral("北京海淀")); QVERIFY(!service.weatherUpdatedAt().isValid());
        FakeHttp otherHttp; services::DataService restarted(paths, &otherHttp, nullptr, [&] { return now; });
        restarted.configure(c, key); QCOMPARE(restarted.cityName(), service.cityName());
        QVERIFY(otherHttp.calls.isEmpty()); // Merely loading a cached name does not query.
        service.lookupCity(); QCOMPARE(http.calls.size(), 2);
        http.finish(1, {}, 429, "120");
        QCOMPARE(service.cityName(), QStringLiteral("北京海淀")); // Failed refresh retains this coordinate's name.
        QVERIFY(service.cityLookupMessage().contains(QStringLiteral("HTTP 429")));
        restarted.lookupCity(); QVERIFY(otherHttp.calls.isEmpty()); // Retry-After survives restart.
        auto different = c; different.longitude = 10;
        restarted.configure(different, {key.key, "different-city-revision"});
        restarted.lookupCity(); QVERIFY(otherHttp.calls.isEmpty()); // Host/coordinate/key identity cannot bypass it.
        now = now.addSecs(60); service.lookupCity(); QCOMPARE(http.calls.size(), 2);
        now = now.addSecs(60); service.lookupCity(); QCOMPARE(http.calls.size(), 3);
        c.longitude = 121.47; c.latitude = 31.23;
        service.configure(c, key); QVERIFY(service.cityName().isEmpty()); QVERIFY(!service.cityLookupBusy());
        http.finish(2, city()); QVERIFY(service.cityName().isEmpty()); // Old coordinate's response cannot update the UI.
        service.lookupCity(); QCOMPARE(http.calls.size(), 4); // A new coordinate can be queried immediately.
        http.finish(3, city(QStringLiteral("黄浦"), QStringLiteral("上海")));
        QCOMPARE(service.cityName(), QStringLiteral("上海黄浦"));
        for (const auto &file : QDir(paths.cacheDir).entryList({"*.json"}, QDir::Files)) {
            QFile f(paths.cacheDir + '/' + file); QVERIFY(f.open(QIODevice::ReadOnly)); QVERIFY(!f.readAll().contains(key.key.toUtf8()));
        }
    }
    void windAtlasMapping()
    {
        const auto directions = QStringLiteral(
            "n nne ne ene e ese se sse s ssw sw wsw w wnw nw nnw none vrb").split(QLatin1Char(' '));
        for (int row = 0; row < directions.size(); ++row) {
            for (int grade = 0; grade <= 17; ++grade) {
                const auto cell = core::windIconCell(directions[row].toUpper(), QString::number(grade));
                QCOMPARE(cell.row, row);
                QCOMPARE(cell.column, grade);
            }
        }
        QCOMPARE(core::windIconCell(" n ", " 2-3 ").column, 3);
        QCOMPARE(core::windIconCell("ne", "9–10级").column, 10);
        QCOMPARE(core::windIconCell("vrb", "16～17").column, 17);
        QCOMPARE(core::windIconCell("none", "0").column, 0);
        for (const auto &invalid : {"", "—", "-1", "18", "99", "2-18", "4-3", "1.5", "3junk", "1-2-3"}) {
            const auto cell = core::windIconCell("n", QString::fromUtf8(invalid));
            QCOMPARE(cell.column, core::WindIconUnknown);
            QCOMPARE(cell.row, 0); // Missing grade does not lose a known direction.
        }
        for (const auto &invalid : {"", "unknown", "north"}) {
            const auto cell = core::windIconCell(QString::fromUtf8(invalid), "12");
            QCOMPARE(cell.column, 12); // Missing direction does not lose a known grade.
            QCOMPARE(cell.row, core::WindIconUnknown);
        }
    }
    void parsersAndTimeZones()
    {
        QString error;
        const QTimeZone zone("Asia/Shanghai");
        QCOMPARE(services::parseDaily(daily(), zone, &error).size(), 3); QVERIFY(error.isEmpty());
        QVERIFY(services::parseDaily({}, zone, &error).isEmpty()); QVERIFY(!error.isEmpty());
        auto response = hourly();
        auto hours = services::parseHourly(response, &error);
        QCOMPARE(hours.size(), 2); QVERIFY(error.isEmpty());
        QCOMPARE(hours.first().toObject().value("time").toString(), QStringLiteral("2026-12-23T18:00:00Z"));
        auto bad = hour("2026-12-24T04:00:00+08:00"); bad.insert("humidity", 2);
        QVERIFY(services::parseHourly({{"hours", QJsonArray{bad}}}, &error).isEmpty());
        QVERIFY(services::parseHourly({{"hours", QJsonArray{hour("2026-12-24T04:00:00")}}}, &error).isEmpty());
        // Europe/Berlin fall-back: preserve both 02:00 instants with different offsets.
        hours = services::parseHourly({{"hours", QJsonArray{hour("2026-10-25T02:00:00+01:00"), hour("2026-10-25T02:00:00+02:00")}}}, &error);
        QCOMPARE(hours.size(), 2);
        const QTimeZone berlin("Europe/Berlin");
        const auto first = QDateTime::fromString(hours[0].toObject().value("time").toString(), Qt::ISODate).toTimeZone(berlin);
        const auto second = QDateTime::fromString(hours[1].toObject().value("time").toString(), Qt::ISODate).toTimeZone(berlin);
        QCOMPARE(first.time(), second.time()); QVERIFY(first.offsetFromUtc() != second.offsetFromUtc());
        const auto spring = QDateTime::fromString("2026-03-29T01:00:00Z", Qt::ISODate).toTimeZone(berlin);
        QCOMPARE(spring.time().hour(), 3); // No invented 02:00 forecast.
        QCOMPARE(services::parseHolidays(holiday(), 2026, &error).size(), 2);
        QVERIFY(services::parseHolidays({{"code", 0}, {"holiday", QJsonObject()}}, 2026, &error).isEmpty());
        QCOMPARE(services::windArrow("n"), QStringLiteral("↓")); QCOMPARE(services::windArrow("sw"), QStringLiteral("↗"));
        QCOMPARE(services::iconGlyph("100"), QString(QChar(61697)));
        const auto live = services::parseCurrent(current(), &error);
        QVERIFY(error.isEmpty()); QCOMPARE(live.size(), 1);
        QCOMPARE(live[0].toObject().value("temp").toDouble(), 6.0);
        QCOMPARE(live[0].toObject().value("time").toString(), QStringLiteral("2026-12-23T23:55:00Z"));
        auto invalidCurrent = current(); invalidCurrent.insert("validTime", "2026-12-24T07:55:00");
        QVERIFY(services::parseCurrent(invalidCurrent, &error).isEmpty()); QVERIFY(!error.isEmpty());
        invalidCurrent = current(); invalidCurrent.insert("temperature", QJsonObject{{"value", 45}, {"unit", "°F"}});
        QVERIFY(services::parseCurrent(invalidCurrent, &error).isEmpty()); QVERIFY(!error.isEmpty());
        QVERIFY(services::parseCurrent({}, &error).isEmpty()); QVERIFY(!error.isEmpty());
    }
    void independentPersistentLimitsAndIsolation()
    {
        QTemporaryDir dir; const auto paths = services::makeAppPaths(dir.path());
        auto now = QDateTime::fromString("2026-12-24T00:00:00Z", Qt::ISODate);
        FakeHttp http; services::DataService service(paths, &http, nullptr, [&] { return now; });
        const services::Credentials fake{"fake-test-only-key", "revision-1"};
        service.configure(config(), fake); service.refresh(2026);
        QCOMPARE(http.calls.size(), 4);
        QVERIFY(http.calls[0].key.isEmpty()); QCOMPARE(http.calls[1].key, fake.key.toUtf8());
        QVERIFY(!http.calls[1].url.toString().contains(fake.key));
        QCOMPARE(QUrlQuery(http.calls[1].url).queryItemValue("days"), QStringLiteral("3"));
        QVERIFY(http.calls[3].url.path().contains(QStringLiteral("/current/")));
        QVERIFY(!QUrlQuery(http.calls[3].url).hasQueryItem(QStringLiteral("hours")));
        service.refresh(2026); QCOMPARE(http.calls.size(), 4); // In-flight lock.
        http.finish(0, holiday()); http.finish(1, {}, 401); http.finish(2, hourly()); http.finish(3, current());
        QVERIFY(service.daily().isEmpty()); QCOMPARE(service.hourly().size(), 2);
        QVERIFY(!service.current().isEmpty()); QCOMPARE(service.weatherUpdatedAt(), now);
        service.refresh(2026); QCOMPARE(http.calls.size(), 4); // Failure limits independently.
        FakeHttp restartHttp; services::DataService restarted(paths, &restartHttp, nullptr, [&] { return now; });
        restarted.configure(config(), fake); restarted.refresh(2026); QVERIFY(restartHttp.calls.isEmpty());
        QCOMPARE(restarted.current(), service.current()); QCOMPARE(restarted.weatherUpdatedAt(), now);
        auto other = config(); other.longitude = 10.11111;
        restarted.configure(other, {fake.key, "revision-2"}); restarted.refresh(2026);
        QVERIFY(restartHttp.calls.isEmpty()); QVERIFY(restarted.hourly().isEmpty());
        QVERIFY(restarted.current().isEmpty()); QVERIFY(!restarted.weatherUpdatedAt().isValid());
        now = now.addSecs(-7200); restarted.refresh(2026); QVERIFY(restartHttp.calls.isEmpty()); // Clock rollback waits.
        now = now.addSecs(10801); restarted.refresh(2026); QCOMPARE(restartHttp.calls.size(), 3);
        restartHttp.finish(0, {}, 429, "7200"); restartHttp.finish(1, hourly()); restartHttp.finish(2, current());
        now = now.addSecs(3601); restarted.refresh(2026); QCOMPARE(restartHttp.calls.size(), 5); // Hourly and current only.
        restartHttp.finish(3, hourly()); restartHttp.finish(4, current());
        now = now.addSecs(3599); restarted.refresh(2026); QCOMPARE(restartHttp.calls.size(), 6); // Daily eligible.
        restartHttp.finish(5, daily());
        for (const auto &file : QDir(paths.cacheDir).entryList({"*.json"}, QDir::Files)) {
            QFile f(paths.cacheDir + '/' + file); QVERIFY(f.open(QIODevice::ReadOnly)); QVERIFY(!f.readAll().contains(fake.key.toUtf8()));
        }
    }
    void forcedRefreshAndFailureSignals()
    {
        QTemporaryDir dir; const auto paths = services::makeAppPaths(dir.path());
        auto now = QDateTime::fromString("2026-12-24T00:00:00Z", Qt::ISODate);
        FakeHttp http; services::DataService service(paths, &http, nullptr, [&] { return now; });
        const services::Credentials key{"fake-forced-refresh-key", "forced-refresh"};
        service.configure(config(), key);
        QSignalSpy failures(&service, &services::DataService::requestFailed);
        service.refresh(2026); http.succeed();
        const auto oldCurrent = service.current();
        const auto oldUpdated = service.weatherUpdatedAt();
        service.refresh(2026); QCOMPARE(http.calls.size(), 4);
        service.refresh(2026, true); QCOMPARE(http.calls.size(), 8);
        service.refresh(2026, true); service.refresh(2026); QCOMPARE(http.calls.size(), 8); // In-flight batch coalescing.
        http.finish(4, holiday()); http.finish(5, {}, 401); http.finish(6, {}, 200);
        auto failed = std::move(http.calls[7].done);
        failed({0, key.key.toUtf8(), {}, key.key}); // Never surface body/transport-provided secrets.
        QCOMPARE(failures.size(), 3); QCOMPARE(service.current(), oldCurrent); QCOMPARE(service.weatherUpdatedAt(), oldUpdated);
        QVERIFY(failures[0][1].toString().contains(QStringLiteral("HTTP 401")));
        QVERIFY(failures[2][1].toString().contains(QStringLiteral("网络")));
        for (const auto &failure : failures) QVERIFY(!failure[1].toString().contains(key.key));
        service.refresh(2026); QCOMPARE(http.calls.size(), 8); // Automatic failure interval is unchanged.
        now = now.addSecs(1);
        service.refresh(2026, true); QCOMPARE(http.calls.size(), 12); // Can retry immediately after a failure.
        http.finish(8, holiday()); http.finish(9, {}, 429, "120"); http.finish(10, hourly()); http.finish(11, current());
        failures.clear();
        service.refresh(2026, true); QCOMPARE(http.calls.size(), 15); // Only daily is blocked by the server, not other endpoints.
        QCOMPARE(failures.size(), 1); QCOMPARE(failures[0][0].toString(), QStringLiteral("daily"));
        QVERIFY(failures[0][1].toString().contains(QStringLiteral("服务器要求等待")));
        http.finish(12, holiday()); http.finish(13, hourly()); http.finish(14, current());
        now = now.addSecs(120);
        auto moved = config(); moved.longitude = 121.47;
        service.configure(moved, key); QVERIFY(service.current().isEmpty());
        service.refresh(2026, true); QCOMPARE(http.calls.size(), 19); // New coordinates can be fetched inside the old local hour.
        auto movedAgain = moved; movedAgain.longitude = 120.5;
        service.configure(movedAgain, key); failures.clear();
        http.finish(15, holiday()); http.finish(16, {}, 503); http.finish(17, {}, 503); http.finish(18, {}, 503);
        QVERIFY(failures.isEmpty()); QVERIFY(service.current().isEmpty()); // Stale-coordinate failures/data do not affect the new UI.
    }
    void noKeyCorruptionAndOldDataRetention()
    {
        QTemporaryDir dir; const auto paths = services::makeAppPaths(dir.path());
        auto now = QDateTime::fromString("2026-12-24T00:00:00Z", Qt::ISODate);
        FakeHttp http; services::DataService service(paths, &http, nullptr, [&] { return now; });
        service.configure(config(), {}); service.refresh(2026); QCOMPARE(http.calls.size(), 1); http.finish(0, holiday());
        service.configure(config(), {"fake-test-only-key", "revision"}); service.refresh(2026); QCOMPARE(http.calls.size(), 4);
        http.finish(1, daily()); http.finish(2, hourly()); http.finish(3, current()); QCOMPARE(service.daily().size(), 3);
        const auto updated = service.weatherUpdatedAt();
        now = now.addSecs(3601); service.refresh(2026); QCOMPARE(http.calls.size(), 7);
        http.finish(4, {}, 503); http.finish(5, {}, 503); http.finish(6, {}, 503);
        QCOMPARE(service.daily().size(), 3); QCOMPARE(service.status(), QStringLiteral("缓存"));
        QCOMPARE(service.current().value("temp").toDouble(), 6.0);
        QCOMPARE(service.status(QStringLiteral("current")), QStringLiteral("缓存"));
        QCOMPARE(service.weatherUpdatedAt(), updated); // A failed fetch is not a new update.
        const auto name = QDir(paths.cacheDir).entryList({"daily-*.json"}, QDir::Files).filter(QRegularExpression("daily-[0-9a-f]{64}\\.json")).first();
        QFile file(paths.cacheDir + '/' + name); QVERIFY(file.open(QIODevice::WriteOnly)); file.write("{broken"); file.close();
        service.refresh(2026); QCOMPARE(http.calls.size(), 7);
        QVERIFY(file.open(QIODevice::ReadOnly)); QCOMPARE(file.readAll(), QByteArray("{broken"));
    }
    void credentialsRoundTrip()
    {
        QTemporaryDir dir; QString error;
        const QString path = dir.filePath("credential");
        services::Credentials credential{"fake-test-only-key", "revision"};
        QVERIFY(services::writeCredentials(path, credential, &error)); QVERIFY(error.isEmpty());
        QCOMPARE(services::readCredentials(path, &error).key, credential.key); QVERIFY(error.isEmpty());
        QVERIFY(!services::validApiKey("key\r\nHeader: bad"));
        credential.key = "bad key"; QVERIFY(!services::writeCredentials(path, credential, &error));
#ifndef Q_OS_WIN
        QVERIFY(QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ReadOther));
        QVERIFY(services::readCredentials(path, &error).key.isEmpty()); QVERIFY(!error.isEmpty());
#endif
    }
    void httpLimitsRedirectAndCancellation()
    {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        services::QtHttpClient client(1000, 1200);
        QObject context;
        services::HttpResult result;
        bool finished = false;
        int replies = 0;
        QByteArray payload = "HTTP/1.1 302 Found\r\nLocation: https://example.invalid/must-not-follow\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
        connect(&server, &QTcpServer::newConnection, &context, [&] {
            auto *socket = server.nextPendingConnection(); ++replies;
            connect(socket, &QTcpSocket::readyRead, socket, [&, socket] {
                const auto request = socket->readAll();
                if (!request.contains("\r\n\r\n")) return;
                if (!payload.isEmpty()) { socket->write(payload); socket->disconnectFromHost(); }
            });
            connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        });
        const auto url = QUrl(QStringLiteral("http://127.0.0.1:%1/test").arg(server.serverPort()));
        auto run = [&] { finished = false; client.get(url, "fake-test-key", &context, [&](services::HttpResult r) { result = r; finished = true; }); };
        run(); QTRY_VERIFY_WITH_TIMEOUT(finished, 3000); QCOMPARE(result.status, 302); QCOMPARE(replies, 1);
        payload = "HTTP/1.1 200 OK\r\nContent-Length: 1100000\r\nConnection: close\r\n\r\n" + QByteArray(1100000, 'x');
        run(); QTRY_VERIFY_WITH_TIMEOUT(finished, 3000); QVERIFY(!result.error.isEmpty()); QVERIFY(result.body.isEmpty());
        payload.clear(); run(); QTRY_VERIFY_WITH_TIMEOUT(finished, 3000); QVERIFY(!result.error.isEmpty()); // Stalled response.
        bool calledAfterDestroy = false;
        auto *cancelled = new QObject;
        client.get(url, {}, cancelled, [&](services::HttpResult) { calledAfterDestroy = true; });
        delete cancelled;
        QTest::qWait(250); QVERIFY(!calledAfterDestroy);
    }
    void boundedDiagnosticLog()
    {
        QTemporaryDir dir; const auto path = dir.filePath("logs/aiomon.log");
        QVERIFY(services::appendDiagnostic(path, services::LogEvent::Started));
        QFile file(path); QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Append));
        file.write(QByteArray(256 * 1024, 'x')); file.close();
        QVERIFY(services::appendDiagnostic(path, services::LogEvent::RequestFailed, services::LogEndpoint::Daily, 401));
        QVERIFY(QFileInfo::exists(path + ".1")); QVERIFY(file.size() < 1024);
        QVERIFY(file.open(QIODevice::ReadOnly)); const auto line = file.readAll();
        QVERIFY(line.contains("request-failed")); QVERIFY(!line.contains("fake-test-key")); file.close();
        QLockFile lock(path + ".lock"); QVERIFY(lock.tryLock(0));
        QVERIFY(!services::appendDiagnostic(path, services::LogEvent::Stopped));
    }
    void malformedCacheAndStorageFailure()
    {
        QTemporaryDir dir; const auto paths = services::makeAppPaths(dir.path());
        auto now = QDateTime::fromString("2026-12-24T00:00:00Z", Qt::ISODate);
        FakeHttp http; services::DataService service(paths, &http, nullptr, [&] { return now; });
        service.configure(config(), {"fake-test-only-key", "revision"}); service.refresh(2026); http.succeed();
        const auto name = QDir(paths.cacheDir).entryList({"daily-*.json"}, QDir::Files).filter(QRegularExpression("daily-[0-9a-f]{64}\\.json")).first();
        services::JsonStore store; QString error;
        auto cache = store.read(paths.cacheDir + '/' + name, &error);
        auto data = cache.value("data").toArray(); auto day = data[0].toObject();
        day.insert("min", 100); data[0] = day; cache.insert("data", data);
        QVERIFY(store.write(paths.cacheDir + '/' + name, cache, &error));
        now = now.addSecs(3601); service.refresh(2026);
        QCOMPARE(http.calls.size(), 6); // Only hourly/current; malformed daily is preserved.
        http.finish(4, hourly()); http.finish(5, current());
        QCOMPARE(store.read(paths.cacheDir + '/' + name, &error), cache);
        QVERIFY(!service.diagnostics().value("daily").toObject().value("error").toString().isEmpty());
        class FailingStore final : public services::JsonStore {
            bool write(const QString &, const QJsonObject &, QString *error) const override { *error = QStringLiteral("synthetic write failure"); return false; }
        } failingStore;
        QTemporaryDir other; FakeHttp blocked;
        services::DataService cannotPersist(services::makeAppPaths(other.path()), &blocked, nullptr, [&] { return now; }, &failingStore);
        cannotPersist.configure(config(), {"fake-test-only-key", "revision"}); cannotPersist.refresh(2026);
        QVERIFY(blocked.calls.isEmpty()); // Fail closed before issuing any request.
    }
    void mergeCleanupConcurrencyAndRetryAfterDate()
    {
        QTemporaryDir dir; const auto paths = services::makeAppPaths(dir.path());
        auto now = QDateTime::fromString("2026-12-24T00:00:00Z", Qt::ISODate);
        FakeHttp http, other;
        services::DataService service(paths, &http, nullptr, [&] { return now; });
        services::DataService concurrent(paths, &other, nullptr, [&] { return now; });
        const services::Credentials fake{"fake-test-only-key", "merge"};
        service.configure(config(), fake); concurrent.configure(config(), fake);
        service.refresh(2026); concurrent.refresh(2026); QVERIFY(other.calls.isEmpty());
        http.finish(0, {}, 429, now.addSecs(90000).toString(Qt::RFC2822Date).toLatin1());
        http.finish(1, daily()); http.finish(2, hourly()); http.finish(3, current());
        service.refresh(2026, true); QCOMPARE(http.calls.size(), 7); // Forced weather bypasses the local hour, not holiday Retry-After.
        http.finish(4, daily()); http.finish(5, hourly()); http.finish(6, current());
        now = now.addSecs(3601); service.refresh(2026); QCOMPARE(http.calls.size(), 10);
        http.finish(7, {}, 200); http.finish(9, current()); // Invalid daily body retains last good data.
        http.finish(8, {{"hours", QJsonArray{hour("2026-12-24T04:00:00+08:00", 22), hour("2026-12-24T06:00:00+08:00", 23)}}});
        QCOMPARE(service.hourly().size(), 3); // Retain 02:00 and replace existing 04:00.
        QCOMPARE(service.hourly()[1].toObject().value("temp").toDouble(), 22.0);
        now = QDateTime::fromString("2026-12-24T16:00:01Z", Qt::ISODate); // New city date.
        service.refresh(2026); QCOMPARE(http.calls.size(), 13);
        http.finish(10, {}, 503); http.finish(12, current());
        http.finish(11, {{"hours", QJsonArray{hour("2026-12-24T22:00:00+08:00"), hour("2026-12-25T02:00:00+08:00", 24)}}});
        QCOMPARE(service.hourly().size(), 1); QCOMPARE(service.hourly()[0].toObject().value("temp").toDouble(), 24.0);
        now = QDateTime::fromString("2026-12-25T01:00:00Z", Qt::ISODate);
        service.refresh(2026, true); QCOMPARE(http.calls.size(), 17); // Holiday and all weather endpoints eligible.
        http.finish(13, holiday()); http.finish(14, daily()); http.finish(15, hourly()); http.finish(16, current());
        service.refresh(2027); QCOMPARE(http.calls.size(), 18); // Only explicitly browsed year.
        http.finish(17, {{"code", 0}, {"holiday", QJsonObject{{"01-01", QJsonObject{{"holiday", true}, {"name", "新年"}}}}}});
        FakeHttp offline; services::DataService restarted(paths, &offline, nullptr, [&] { return now; });
        restarted.configure(config(), fake); restarted.refresh(2026);
        QVERIFY(restarted.yearKnown(2027)); QVERIFY(offline.calls.isEmpty()); // Adjacent cached year, no request.
    }
    void counterRatesAndRoutes()
    {
        platform::CounterRate rate;
        QVERIFY(!rate.update("a", 1000, 0)); QCOMPARE(*rate.update("a", 3000, 2000), 1000ULL);
        QVERIFY(!rate.update("a", 0, 1000)); QVERIFY(!rate.update("b", 3000, 1000));
        QVERIFY(!rate.update("b", 4000, 0)); QVERIFY(!rate.update("b", 9000, 30000));
        QCOMPARE(*rate.update("b", 10000, 1000), 1000ULL);
        QCOMPARE(platform::defaultRouteInterface("Iface Destination Gateway Flags RefCnt Use Metric Mask\neth0 00000000 00000000 0003 0 0 100 00000000\nvpn0 00000000 00000000 0003 0 0 10 00000000", ""), QStringLiteral("vpn0"));
        QCOMPARE(platform::defaultRouteInterface("", "00000000000000000000000000000000 00 00000000000000000000000000000000 00 00000000000000000000000000000000 00000010 00000000 00000000 00000001 eth6"), QStringLiteral("eth6"));
        QCOMPARE(platform::defaultRouteInterface("dead0 00000000 00000000 0003 0 0 1 00000000\neth0 00000000 00000000 0003 0 0 100 00000000", "", {"eth0"}), QStringLiteral("eth0"));
        QVERIFY(platform::defaultRouteInterface("eth0 00000000 00000000 0201 0 0 1 00000000", "").isEmpty());
    }
};
QTEST_GUILESS_MAIN(ServicesTest)
#include "test_services.moc"
