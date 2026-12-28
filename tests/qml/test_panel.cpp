#include "app/dashboard_controller.h"
#include "app/demo_data.h"

#include <QApplication>
#include <QOperatingSystemVersion>
#include <QQmlApplicationEngine>
#include <QQmlError>
#include <QQuickItem>
#include <QQuickWindow>
#include <QtTest>
#include <QTemporaryDir>
#include <QFontDatabase>
#include <QLockFile>

class OfflineHttp final : public aiomon::services::HttpClient {
public:
    int calls = 0;
    void get(const QUrl &, const QByteArray &, QObject *context, aiomon::services::HttpDone done) override
    {
        ++calls;
        QTimer::singleShot(0, context, [done = std::move(done)] { done({503, {}, {}, {}}); });
    }
};

using aiomon::app::DashboardController;

class RotatingDiskCollector final : public aiomon::platform::SystemCollector {
public:
    aiomon::platform::SystemSnapshot sample() override
    {
        aiomon::platform::SystemSnapshot snapshot;
        snapshot.sampledAt = QDateTime::currentDateTimeUtc();
        snapshot.cpu.status.valid = true;
        snapshot.memory.status.valid = true;
        snapshot.memory.totalBytes = 100;
        snapshot.disk.status.valid = true;
        snapshot.disk.target = selected_;
        snapshot.disk.totalBytes = 100;
        snapshot.disk.throughputStatus.valid = true;
        snapshot.network.status.valid = true;
        snapshot.diskTargets = {QStringLiteral("D:/"), QStringLiteral("C:/")};
        return snapshot;
    }

    void setDiskTarget(const QString &target) override
    {
        if (!target.isEmpty())
            selected_ = target;
    }

private:
    QString selected_ = QStringLiteral("C:/");
};

class PanelTest final : public QObject {
    Q_OBJECT

private slots:
    void weatherHeaderAndCurrentKeepOtherGeometry()
    {
        QTemporaryDir dir;
        const auto paths = aiomon::services::makeAppPaths(dir.path());
        QString error;
        QVERIFY(aiomon::services::ensureDataDirectories(paths, &error));
        const auto now = QDateTime::fromString("2027-12-25T10:15:30Z", Qt::ISODate);
        auto clock = [now] { return now; };
        aiomon::app::DemoHttp http(clock);
        auto config = aiomon::services::defaultConfig();
        config.cityName = QStringLiteral("北京海淀");
        config.qWeatherHost = QStringLiteral("demo.re.qweatherapi.com");
        aiomon::services::Credentials fake{QStringLiteral("fake-layout-test"), QStringLiteral("layout")};
        QVERIFY(aiomon::services::writeCredentials(paths.credentialsFile, fake, &error));
        DashboardController controller(config.cityName, nullptr,
            [] { return std::make_unique<aiomon::app::DemoCollector>(); }, true, clock);
        controller.initialize(paths, config, &http);
        QTRY_COMPARE(controller.currentWeather().value(QStringLiteral("temperature")).toString(), QStringLiteral("13°"));
        QCOMPARE(controller.weatherUpdatedText(), QStringLiteral("27年12月25日 18:15:30 更新"));
        QCOMPARE(controller.forecasts().size(), 3);
        QCOMPARE(controller.currentWeather().value(QStringLiteral("glyph")).toString(), aiomon::services::iconGlyph(QStringLiteral("100")));
        QCOMPARE(controller.currentWeather().value(QStringLiteral("windIndex")).toInt(), 10);
        QVERIFY(controller.currentWeather().value(QStringLiteral("tooltip")).toString().contains(QStringLiteral("当前天气")));

        QQmlApplicationEngine engine;
        engine.setInitialProperties({{QStringLiteral("dashboard"), QVariant::fromValue(&controller)},
            {QStringLiteral("desktopIsWindows"), QOperatingSystemVersion::currentType() == QOperatingSystemVersion::Windows}});
        QSignalSpy warnings(&engine, &QQmlEngine::warnings);
        engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
        QCOMPARE(engine.rootObjects().size(), 1);
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        window->show();
        QVERIFY(QTest::qWaitForWindowExposed(window));
        const auto find = [](QQuickItem *item, const QString &name, const auto &self) -> QQuickItem * {
            if (item->objectName() == name) return item;
            for (auto *child : item->childItems())
                if (auto *found = self(child, name, self)) return found;
            return nullptr;
        };
        const auto get = [&](const QString &name) { return find(window->contentItem(), name, find); };
        auto *header = get(QStringLiteral("weather-header"));
        auto *city = get(QStringLiteral("weather-city"));
        auto *updated = get(QStringLiteral("weather-updated"));
        auto *current = get(QStringLiteral("weather-current"));
        QVERIFY(header); QVERIFY(city); QVERIFY(updated); QVERIFY(current);
        QCOMPARE(header->position(), QPointF(218, 286));
        QCOMPARE(city->property("text").toString(), config.cityName);
        QCOMPARE(updated->property("text").toString(), controller.weatherUpdatedText());
        QVERIFY(!updated->property("truncated").toBool());
        QVERIFY(city->x() + city->width() < updated->x());
        QVERIFY(header->y() + header->height() < current->y());
        QCOMPARE(current->position(), QPointF(217, 316));
        for (int i = 0; i < 3; ++i) {
            auto *forecast = get(QStringLiteral("weather-forecast-%1").arg(i));
            QVERIFY(forecast);
            QCOMPARE(forecast->position(), QPointF(292 + i * 65, current->y()));
            QCOMPARE(forecast->size(), current->size());
        }
        for (int i = 0; i < 12; ++i) {
            auto *hour = get(QStringLiteral("weather-hourly-%1").arg(i));
            QVERIFY(hour);
            QCOMPARE(hour->position(), QPointF(207 + i * 22, 390));
            QVERIFY(current->y() + current->height() <= hour->y());
        }
        auto *firstDay = get(QStringLiteral("calendar-day-0"));
        QVERIFY(firstDay); QCOMPARE(firstDay->position(), QPointF(217, 101));
        QCOMPARE(window->size(), QSize(500, 522));
        QTest::qWait(150);
        const QString preview = qEnvironmentVariable("AIOMON_WEATHER_PREVIEW");
        if (!preview.isEmpty()) QVERIFY(window->grabWindow().save(preview));
        for (double scale : {1.25, 1.5, 2.0}) {
            controller.setPanelScale(scale);
            QTRY_COMPARE(window->size(), QSize(qRound(500 * scale), qRound(522 * scale)));
            QVERIFY(!updated->property("truncated").toBool());
            QCOMPARE(current->position(), QPointF(217, 316));
        }
        QVERIFY(warnings.isEmpty());
        window->hide();
    }
    void repeatedDstHourAndMissingSpringHour()
    {
        class DstHttp final : public aiomon::services::HttpClient {
        public:
            bool spring = false;
            void get(const QUrl &url, const QByteArray &, QObject *context, aiomon::services::HttpDone done) override
            {
                QJsonObject response;
                if (url.path().contains(QStringLiteral("/hourly/"))) {
                    QJsonArray hours;
                    const auto times = spring ? QStringList{"2026-03-29T01:00:00+01:00", "2026-03-29T03:00:00+02:00"}
                        : QStringList{"2026-10-25T02:00:00+01:00", "2026-10-25T02:00:00+02:00"};
                    int temperature = 20;
                    for (const auto &time : times) hours.append(QJsonObject{{"forecastTime", time}, {"temperature", QJsonObject{{"value", temperature--}, {"unit", "°C"}}}});
                    response.insert("hours", hours);
                }
                QTimer::singleShot(0, context, [done = std::move(done), response] { done({200, QJsonDocument(response).toJson(), {}, {}}); });
            }
        };
        for (const bool spring : {false, true}) {
            QTemporaryDir dir; const auto paths = aiomon::services::makeAppPaths(dir.path());
            QString error; QVERIFY(aiomon::services::ensureDataDirectories(paths, &error));
            aiomon::services::Credentials fake{QStringLiteral("fake-test-only"), QStringLiteral("dst")};
            QVERIFY(aiomon::services::writeCredentials(paths.credentialsFile, fake, &error));
            auto config = aiomon::services::defaultConfig(); config.qWeatherHost = QStringLiteral("fake.re.qweatherapi.com"); config.timeZone = QStringLiteral("Europe/Berlin");
            DstHttp http; http.spring = spring;
            const auto now = QDateTime::fromString(spring ? "2026-03-29T00:30:00Z" : "2026-10-25T00:30:00Z", Qt::ISODate);
            DashboardController controller(QStringLiteral("DST"), nullptr, {}, false, [now] { return now; });
            controller.initialize(paths, config, &http);
            QTest::qWait(20);
            const auto slot = controller.hours()[1].toMap();
            QCOMPARE(slot.value(QStringLiteral("valid")).toBool(), !spring);
            if (!spring) {
                QCOMPARE(slot.value(QStringLiteral("temp")).toDouble(), 19.0); // Earlier instant despite reverse response order.
                QVERIFY(slot.value(QStringLiteral("tooltip")).toString().contains(QStringLiteral("+01:00")));
                QVERIFY(slot.value(QStringLiteral("tooltip")).toString().contains(QStringLiteral("+02:00")));
            }
        }
    }
    void demoIsOfflineAndHistoryBounded()
    {
        QTemporaryDir dir; const auto paths = aiomon::services::makeAppPaths(dir.path());
        QString error; QVERIFY(aiomon::services::ensureDataDirectories(paths, &error));
        auto config = aiomon::services::defaultConfig(); config.qWeatherHost = QStringLiteral("demo.re.qweatherapi.com");
        aiomon::services::Credentials fake{QStringLiteral("fake-demo-only"), QStringLiteral("demo")};
        QVERIFY(aiomon::services::writeCredentials(paths.credentialsFile, fake, &error));
        aiomon::app::DemoHttp http;
        DashboardController controller(QStringLiteral("演示"), nullptr, [] { return std::make_unique<aiomon::app::DemoCollector>(); }, true);
        controller.initialize(paths, config, &http);
        QTRY_VERIFY(controller.hours()[0].toMap().value(QStringLiteral("valid")).toBool());
        QVERIFY(controller.demoMode());
        QVERIFY(!controller.applySettings(controller.settings(), QStringLiteral("fake-replacement"), false));
        QCOMPARE(aiomon::services::readCredentials(paths.credentialsFile, &error).key, fake.key);
        QVERIFY(!controller.hours()[4].toMap().value(QStringLiteral("valid")).toBool()); // Missing 08:00.
        QCOMPARE(controller.forecasts()[0].toMap().value(QStringLiteral("glyph")).toString(), aiomon::services::iconGlyph(QStringLiteral("100")));
        const int font = QFontDatabase::addApplicationFont(QStringLiteral(":/assets/fonts/qweather-icons.ttf"));
        QVERIFY(font >= 0); QVERIFY(!QFontDatabase::applicationFontFamilies(font).isEmpty());
        QTRY_VERIFY(!controller.metrics().value(QStringLiteral("cpuHistory")).toList().isEmpty());
        QVERIFY(controller.metrics().value(QStringLiteral("cpuHistory")).toList().size() <= 120);
    }
    void settingsApplyWithoutNetwork()
    {
        QTemporaryDir dir;
        const auto paths = aiomon::services::makeAppPaths(dir.path());
        QString error;
        QVERIFY(aiomon::services::ensureDataDirectories(paths, &error));
        OfflineHttp http;
        DashboardController controller(QStringLiteral("北京"));
        controller.initialize(paths, aiomon::services::defaultConfig(), &http);
        auto values = controller.settings();
        values.insert(QStringLiteral("cityName"), QStringLiteral("测试城市"));
        values.insert(QStringLiteral("latitude"), QStringLiteral("not-a-number"));
        QVERIFY(!controller.applySettings(values, {}, false));
        values.insert(QStringLiteral("latitude"), QStringLiteral("39.123456"));
        values.insert(QStringLiteral("backgroundOpacity"), QStringLiteral("0.42"));
        QVERIFY(controller.applySettings(values, QStringLiteral("fake-test-key"), false));
        QCOMPARE(controller.cityName(), QStringLiteral("测试城市"));
        QCOMPARE(controller.backgroundOpacity(), 0.42);
        QVERIFY(controller.settings().value(QStringLiteral("keyConfigured")).toBool());
        QVERIFY(!controller.settings().contains(QStringLiteral("key")));
        QCOMPARE(controller.forecasts().size(), 3); QCOMPARE(controller.hours().size(), 12);
        for (const auto &h : controller.hours()) QVERIFY(!h.toMap().value(QStringLiteral("valid")).toBool());
        QCOMPARE(aiomon::services::readConfig(paths.configFile, &error).latitude, 39.123456);
        QCOMPARE(aiomon::services::readConfig(paths.configFile, &error).backgroundOpacity, 0.42);
        QVERIFY(controller.applySettings(values, {}, true));
        QVERIFY(!controller.settings().value(QStringLiteral("keyConfigured")).toBool());
        QTest::qWait(10);
        QCOMPARE(http.calls, 1); // Holiday only; missing Host prevents weather requests.
    }
    void diskLabelRotatesMountedVolumes()
    {
        QTemporaryDir dir;
        const auto paths = aiomon::services::makeAppPaths(dir.path());
        QString error;
        QVERIFY(aiomon::services::ensureDataDirectories(paths, &error));
        OfflineHttp http;
        DashboardController controller(QStringLiteral("北京"), nullptr,
            [] { return std::make_unique<RotatingDiskCollector>(); });
        controller.initialize(paths, aiomon::services::defaultConfig(), &http);
        QTRY_VERIFY(controller.settings().value(QStringLiteral("diskTargets")).toStringList().contains(QStringLiteral("D:/")));
        QTRY_COMPARE(controller.metrics().value(QStringLiteral("diskLabel")).toString(), QStringLiteral("C:/"));
        controller.nextDisk();
        QTRY_COMPARE(controller.metrics().value(QStringLiteral("diskLabel")).toString(), QStringLiteral("D:/"));
        QCOMPARE(aiomon::services::readConfig(paths.configFile, &error).monitorDrive, QStringLiteral("D:/"));
    }
    void diskLabelMouseClickRotatesMountedVolumes()
    {
        QTemporaryDir dir;
        const auto paths = aiomon::services::makeAppPaths(dir.path());
        QString error;
        QVERIFY(aiomon::services::ensureDataDirectories(paths, &error));
        OfflineHttp http;
        DashboardController controller(QStringLiteral("北京"), nullptr,
            [] { return std::make_unique<RotatingDiskCollector>(); });
        controller.initialize(paths, aiomon::services::defaultConfig(), &http);
        QTRY_COMPARE(controller.metrics().value(QStringLiteral("diskLabel")).toString(), QStringLiteral("C:/"));

        QQmlApplicationEngine engine;
        engine.setInitialProperties({{QStringLiteral("dashboard"), QVariant::fromValue(&controller)},
            {QStringLiteral("desktopIsWindows"), QOperatingSystemVersion::currentType() == QOperatingSystemVersion::Windows}});
        engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
        QCOMPARE(engine.rootObjects().size(), 1);
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        window->show();
        QVERIFY(QTest::qWaitForWindowExposed(window));
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, QPoint(30, 392));
        QTRY_COMPARE(controller.metrics().value(QStringLiteral("diskLabel")).toString(), QStringLiteral("D:/"));
        window->hide();
    }
    void credentialsSurvivePartialSettingsSave()
    {
        QTemporaryDir dir; const auto paths = aiomon::services::makeAppPaths(dir.path());
        QString error; QVERIFY(aiomon::services::ensureDataDirectories(paths, &error));
        OfflineHttp http;
        DashboardController controller(QStringLiteral("北京"));
        controller.initialize(paths, aiomon::services::defaultConfig(), &http);
        auto values = controller.settings(); values.insert(QStringLiteral("cityName"), QStringLiteral("不得应用"));
        QLockFile lock(paths.configFile + QStringLiteral(".lock")); QVERIFY(lock.tryLock(0));
        QVERIFY(!controller.applySettings(values, QStringLiteral("fake-partial-save"), false));
        QVERIFY(controller.settingsMessage().contains(QStringLiteral("凭据已单独安全保存")));
        QCOMPARE(controller.cityName(), QStringLiteral("北京"));
        QVERIFY(!QFileInfo::exists(paths.configFile));
        QCOMPARE(aiomon::services::readCredentials(paths.credentialsFile, &error).key, QStringLiteral("fake-partial-save"));
        QVERIFY(error.isEmpty()); QVERIFY(controller.settings().value(QStringLiteral("keyConfigured")).toBool());
        lock.unlock();
        QVERIFY(controller.applySettings(values, {}, false));
        QCOMPARE(controller.cityName(), QStringLiteral("不得应用"));
        QCOMPARE(aiomon::services::readCredentials(paths.credentialsFile, &error).key, QStringLiteral("fake-partial-save"));
    }
    void damagedCredentialsRequireExplicitReplacement()
    {
        QTemporaryDir dir; const auto paths = aiomon::services::makeAppPaths(dir.path());
        QString error; QVERIFY(aiomon::services::ensureDataDirectories(paths, &error));
        QFile file(paths.credentialsFile); QVERIFY(file.open(QIODevice::WriteOnly));
        const QByteArray corrupt("deliberately invalid credential fixture"); QCOMPARE(file.write(corrupt), qint64(corrupt.size()));
        QVERIFY(file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner)); file.close();
        OfflineHttp http; DashboardController controller(QStringLiteral("北京"));
        controller.initialize(paths, aiomon::services::defaultConfig(), &http);
        QVERIFY(!controller.applySettings(controller.settings(), {}, false));
        QVERIFY(file.open(QIODevice::ReadOnly)); QCOMPARE(file.readAll(), corrupt); file.close();
        QVERIFY(controller.applySettings(controller.settings(), {}, true));
        QVERIFY(aiomon::services::readCredentials(paths.credentialsFile, &error).key.isEmpty()); QVERIFY(error.isEmpty());
    }
    void loadsAndKeepsFixedGeometry()
    {
        DashboardController controller(QStringLiteral("测试城市"));
        QQmlApplicationEngine engine;
        engine.setInitialProperties({{QStringLiteral("dashboard"), QVariant::fromValue(&controller)},
            {QStringLiteral("desktopIsWindows"), QOperatingSystemVersion::currentType() == QOperatingSystemVersion::Windows}});
        QSignalSpy warnings(&engine, &QQmlEngine::warnings);
        engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
        QCOMPARE(engine.rootObjects().size(), 1);
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QCOMPARE(window->width(), 500);
        QCOMPARE(window->height(), 522);
        window->show();
        QVERIFY(QTest::qWaitForWindowExposed(window));
        QTest::qWait(100); // Also exercise Canvas paints, not just QML object construction.
        QCOMPARE(controller.days().size(), 42);
        // Repeater visual delegates are parented to the content item, not QObject-owned
        // by the Repeater. Walk the visual tree to count the actual generated cells.
        const auto countDays = [](QQuickItem *parent, const auto &self) -> int {
            int result = parent->objectName().startsWith(QStringLiteral("calendar-day-")) ? 1 : 0;
            for (auto *child : parent->childItems())
                result += self(child, self);
            return result;
        };
        QCOMPARE(countDays(window->contentItem(), countDays), 42);
        for (const double scale : {1.0, 1.25, 1.5, 2.0}) {
            controller.setPanelScale(scale);
            QTRY_COMPARE(window->width(), qRound(500 * scale));
            QTRY_COMPARE(window->height(), qRound(522 * scale));
            QCOMPARE(countDays(window->contentItem(), countDays), 42);
        }
        controller.moveMonth(-1);
        QCOMPARE(controller.days().size(), 42);
        controller.goToday();
        QCOMPARE(controller.days().size(), 42);
        QVERIFY(controller.cityName() == QStringLiteral("测试城市"));
        QSignalSpy quitRequested(&controller, &DashboardController::quitRequested);
        for (int attempt = 0; attempt < 3; ++attempt) {
            QVERIFY(QMetaObject::invokeMethod(window, "openSettings"));
            QQuickWindow *settings = nullptr;
            for (auto *candidate : QGuiApplication::topLevelWindows()) {
                if (candidate->transientParent() == window)
                    settings = qobject_cast<QQuickWindow *>(candidate);
            }
            QVERIFY(settings);
            QVERIFY(QTest::qWaitForWindowExposed(settings));
            QVERIFY(settings->flags().testFlag(Qt::WindowTitleHint));
            QVERIFY(settings->flags().testFlag(Qt::WindowCloseButtonHint));
            QVERIFY(settings->flags().testFlag(Qt::WindowSystemMenuHint));
            QCOMPARE(settings->minimumWidth(), settings->maximumWidth());
            QCOMPARE(settings->minimumHeight(), settings->maximumHeight());
            auto *closeButton = settings->findChild<QQuickItem *>(QStringLiteral("settings-close-button"));
            QVERIFY(closeButton);
            QVERIFY(QMetaObject::invokeMethod(closeButton, "click"));
            QTRY_VERIFY(!settings->isVisible());
            QCOMPARE(quitRequested.size(), 0); // Closing settings must not quit the panel.
        }
        if (!warnings.isEmpty()) {
            for (const auto &arguments : warnings) {
                for (const auto &error : qvariant_cast<QList<QQmlError>>(arguments.first()))
                    qWarning().noquote() << error.toString();
            }
        }
        QVERIFY(warnings.isEmpty());
        window->hide();
    }
};

QTEST_MAIN(PanelTest)
#include "test_panel.moc"
