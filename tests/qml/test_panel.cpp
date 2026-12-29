#include "app/dashboard_controller.h"
#include "app/demo_data.h"
#include "core/wind_icon.h"

#include <QApplication>
#include <QOperatingSystemVersion>
#include <QQmlApplicationEngine>
#include <QQmlError>
#include <QQuickItem>
#include <QQuickItemGrabResult>
#include <QQuickWindow>
#include <QtTest>
#include <QTemporaryDir>
#include <QFontDatabase>
#include <QFontMetricsF>
#include <QLockFile>
#include <QTimeZone>

#ifdef Q_OS_WIN
#define NOMINMAX
#include <windows.h>
#endif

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
    void windAtlasResourceAndRendering()
    {
        using namespace aiomon::core;
        const QImage atlas(QStringLiteral(":/assets/weather/wind-atlas.png"));
        QVERIFY(!atlas.isNull());
        QVERIFY(atlas.hasAlphaChannel());
        QCOMPARE(atlas.size(), QSize(WindIconColumns * WindIconCellSize, WindIconRows * WindIconCellSize));
        for (int row = 0; row < WindIconRows; ++row) {
            for (int column = 0; column < WindIconColumns; ++column) {
                const auto cell = atlas.copy(column * WindIconCellSize, row * WindIconCellSize,
                                             WindIconCellSize, WindIconCellSize);
                // Compact padding, but no arrow may spill into an adjacent cell.
                for (int i = 0; i < WindIconCellSize; ++i) {
                    QCOMPARE(cell.pixelColor(i, 0).alpha(), 0);
                    QCOMPARE(cell.pixelColor(i, WindIconCellSize - 1).alpha(), 0);
                    QCOMPARE(cell.pixelColor(0, i).alpha(), 0);
                    QCOMPARE(cell.pixelColor(WindIconCellSize - 1, i).alpha(), 0);
                }
                // The variable row deliberately has gaps in its ring.
                if (row != 17) QVERIFY(cell.pixelColor(48, 18).alpha() > 0);
            }
        }
        const auto inkBounds = [&](int column) {
            QRect bounds;
            const auto cell = atlas.copy(column * 96, 0, 96, 96);
            for (int y = 0; y < 96; ++y) for (int x = 0; x < 96; ++x)
                if (cell.pixelColor(x, y) == QColor("#E8EDF2")) bounds |= QRect(x, y, 1, 1);
            return bounds;
        };
        for (int grade = 0; grade <= 17; ++grade) {
            const auto bounds = inkBounds(grade);
            QVERIFY(!bounds.isEmpty());
            QVERIFY(qAbs(bounds.center().x() - 47.5) <= 1.5);
            QVERIFY(qAbs(bounds.center().y() - 47.5) <= 1.5);
        }
        QVERIFY(inkBounds(9).height() > inkBounds(10).height());
        QVERIFY(inkBounds(9).width() < inkBounds(10).width());
        // Cardinal arrows point to the wind source, not the destination.
        for (int row : {0, 4, 8, 12}) {
            const auto cell = atlas.copy(9 * WindIconCellSize, row * WindIconCellSize, WindIconCellSize, WindIconCellSize);
            const QPoint tip = row == 0 ? QPoint(48, 4) : row == 4 ? QPoint(91, 48)
                : row == 8 ? QPoint(48, 91) : QPoint(4, 48);
            QVERIFY(cell.pixelColor(tip).alpha() > 0);
        }

        QQmlEngine engine;
        QQmlComponent component(&engine, QUrl(QStringLiteral("qrc:/qml/WindIcon.qml")));
        QVERIFY2(component.isReady(), qPrintable(component.errorString()));
        QQuickWindow window;
        window.resize(96, 96);
        window.setColor(Qt::transparent);
        QScopedPointer<QObject> object(component.create());
        auto *icon = qobject_cast<QQuickItem *>(object.data());
        QVERIFY(icon);
        icon->setParentItem(window.contentItem());
        icon->setSize(QSizeF(96, 96));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        for (const auto cell : {windIconCell("n", "9"), windIconCell("sw", "10"), windIconCell("vrb", "17"), WindIconCell{}}) {
            QVERIFY(icon->setProperty("column", cell.column));
            QVERIFY(icon->setProperty("row", cell.row));
            QTRY_COMPARE(icon->property("status").toInt(), 1); // Image.Ready
            QCOMPARE(icon->property("sourceClipRect").toRectF(), QRectF(cell.column * 96, cell.row * 96, 96, 96));
            auto grab = icon->grabToImage(QSize(96, 96));
            QVERIFY(grab);
            QSignalSpy ready(grab.data(), &QQuickItemGrabResult::ready);
            QVERIFY(ready.wait());
            const auto image = grab->image();
            QVERIFY(!image.isNull());
            const auto expected = atlas.copy(cell.column * 96, cell.row * 96, 96, 96);
            // Compare solid digit interiors; tolerate backend rounding at edges.
            int interiors = 0;
            for (int y = 20; y < 76; ++y) for (int x = 20; x < 76; ++x) {
                if (expected.pixelColor(x, y) == QColor("#E8EDF2")) {
                    const auto actual = image.pixelColor(x, y);
                    QVERIFY(actual.alpha() > 240);
                    QVERIFY(qAbs(actual.red() - 232) < 5);
                    ++interiors;
                }
            }
            QVERIFY(interiors > 20);
        }
        window.hide();
    }
    void calendarHeaderNavigation_data()
    {
        QTest::addColumn<QString>("cityName");
        QTest::newRow("short-city") << QStringLiteral("北京");
        QTest::newRow("four-character-city") << QStringLiteral("北京海淀");
        QTest::newRow("long-city") << QStringLiteral("北京市海淀区中关村");
    }
    void calendarHeaderNavigation()
    {
        QFETCH(QString, cityName);
        const auto now = QDateTime(QDate(2026, 12, 15), QTime(12, 0), QTimeZone::LocalTime);
        DashboardController controller(cityName, nullptr,
            [] { return std::make_unique<aiomon::app::DemoCollector>(); }, true, [now] { return now; });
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
        auto *year = window->findChild<QQuickItem *>(QStringLiteral("calendar-year"));
        auto *month = window->findChild<QQuickItem *>(QStringLiteral("calendar-month"));
        auto *header = window->findChild<QQuickItem *>(QStringLiteral("calendar-header"));
        auto *city = window->findChild<QQuickItem *>(QStringLiteral("weather-city"));
        QVERIFY(year); QVERIFY(month); QVERIFY(header); QVERIFY(city);
        QVERIFY(!window->findChild<QQuickItem *>(QStringLiteral("calendar-today")));
        QCOMPARE(city->position(), QPointF(218, 21));
        QCOMPARE(city->property("text").toString(), cityName);
        QTRY_COMPARE(city->property("truncated").toBool(), cityName.size() > 4);
        QVERIFY(city->width() <= 96);
        QCOMPARE(qvariant_cast<QFont>(city->property("font")).pixelSize(),
            qvariant_cast<QFont>(year->property("font")).pixelSize());
        QTRY_COMPARE(header->x() + header->width(), 482.0);
        QCOMPARE(header->y(), 21.0);
        QCOMPARE(header->property("spacing").toReal(), -10.0);
        QCOMPARE(year->width(), 56.0);
        QCOMPARE(month->width(), 28.0);
        QTRY_COMPARE(month->mapToScene(QPointF()).x() - year->mapToScene(QPointF(year->width(), 0)).x(), 22.0);
        QFontMetricsF digits(qvariant_cast<QFont>(year->property("font")));
        for (const auto &name : {"calendar-year-previous", "calendar-year-next", "calendar-month-previous", "calendar-month-next"}) {
            auto *arrow = window->findChild<QQuickItem *>(QString::fromLatin1(name));
            QVERIFY(arrow);
            QCOMPARE(arrow->size(), QSizeF(16, 32));
            auto *icon = arrow->findChild<QQuickItem *>(QStringLiteral("calendar-arrow-icon"));
            QVERIFY(icon);
            QCOMPARE(icon->size(), QSizeF(12, 18));
            QCOMPARE(icon->position(), QPointF(arrow->property("forward").toBool() ? -2 : 6, 9));
            QVERIFY(icon->width() < digits.horizontalAdvance(QStringLiteral("0")));
            auto *number = QString::fromLatin1(name).contains(QStringLiteral("year")) ? year : month;
            const qreal textWidth = digits.horizontalAdvance(number->property("text").toString());
            const qreal textLeft = number->mapToScene(QPointF((number->width() - textWidth) / 2, 0)).x();
            const qreal iconLeft = icon->mapToScene(QPointF()).x();
            const qreal gap = arrow->property("forward").toBool()
                ? iconLeft - (textLeft + textWidth) : textLeft - (iconLeft + icon->width());
            QVERIFY(gap >= -4 && gap <= 1); // The canvas includes horizontal padding around the slim stroke.
        }
        auto *yearNext = window->findChild<QQuickItem *>(QStringLiteral("calendar-year-next"));
        auto *monthPrevious = window->findChild<QQuickItem *>(QStringLiteral("calendar-month-previous"));
        QVERIFY(yearNext); QVERIFY(monthPrevious);
        auto *yearHit = yearNext->findChild<QQuickItem *>(QStringLiteral("calendar-arrow-hit-area"));
        auto *monthHit = monthPrevious->findChild<QQuickItem *>(QStringLiteral("calendar-arrow-hit-area"));
        QVERIFY(yearHit); QVERIFY(monthHit);
        QVERIFY(!yearHit->mapRectToScene(yearHit->boundingRect()).intersects(monthHit->mapRectToScene(monthHit->boundingRect())));
        const auto click = [&](const char *name) {
            auto *item = window->findChild<QQuickItem *>(QString::fromLatin1(name));
            QVERIFY(item);
            QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                item->mapToScene(QPointF(item->width() / 2, item->height() / 2)).toPoint());
        };
        for (const double scale : {1.0, 1.25, 1.5, 2.0}) {
            controller.setPanelScale(scale);
            QTRY_COMPARE(window->width(), qRound(500 * scale));
            QVERIFY(city->mapRectToScene(city->boundingRect()).right() < header->mapToScene(QPointF()).x());
            QCOMPARE(header->mapRectToScene(header->boundingRect()).right(), 482 * scale);
            click("calendar-year-previous");
            QCOMPARE(year->property("text").toString(), QStringLiteral("2025"));
            QCOMPARE(month->property("text").toString(), QStringLiteral("12"));
            click("calendar-year-next");
            QCOMPARE(controller.calendarYear(), 2026);
            click("calendar-month-next");
            QCOMPARE(year->property("text").toString(), QStringLiteral("2027"));
            QCOMPARE(month->property("text").toString(), QStringLiteral("01"));
            click("calendar-month-previous");
            QCOMPARE(controller.calendarYear(), 2026);
            QCOMPARE(controller.calendarMonth(), 12);
            QCOMPARE(controller.days().size(), 42);
        }
        controller.moveMonth((1970 - 2026) * 12 - 11);
        click("calendar-year-previous");
        click("calendar-month-previous");
        QCOMPARE(controller.calendarYear(), 1970);
        QCOMPARE(controller.calendarMonth(), 1);
        controller.moveMonth((2099 - 1970) * 12 + 11);
        click("calendar-year-next");
        click("calendar-month-next");
        QCOMPARE(controller.calendarYear(), 2099);
        QCOMPARE(controller.calendarMonth(), 12);
        controller.goToday();
        QCOMPARE(controller.calendarYear(), 2026);
        QCOMPARE(controller.calendarMonth(), 12);
        // Returning today must also restore the selected date, even in the current month.
        int firstOfMonth = -1;
        for (int i = 0; i < controller.days().size(); ++i) {
            const auto day = controller.days()[i].toMap();
            if (day.value(QStringLiteral("current")).toBool() && day.value(QStringLiteral("day")).toInt() == 1) {
                firstOfMonth = i;
                break;
            }
        }
        QVERIFY(firstOfMonth >= 0);
        controller.pickDay(firstOfMonth);
        QVERIFY(controller.days()[firstOfMonth].toMap().value(QStringLiteral("selected")).toBool());
        QVERIFY(!controller.days()[firstOfMonth].toMap().value(QStringLiteral("today")).toBool());
        controller.goToday();
        int selected = 0;
        for (const auto &item : controller.days()) {
            const auto day = item.toMap();
            if (day.value(QStringLiteral("selected")).toBool()) {
                ++selected;
                QVERIFY(day.value(QStringLiteral("today")).toBool());
                QCOMPARE(day.value(QStringLiteral("day")).toInt(), 15);
            }
        }
        QCOMPARE(selected, 1);
        QVERIFY(warnings.isEmpty());
        window->hide();
    }
    void compactHeaderAndWeatherGeometry()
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
        QTRY_COMPARE(controller.cityName(), QStringLiteral("北京海淀"));
        QCOMPARE(controller.weatherUpdatedText(), QStringLiteral("27年12月25日 18:15:30 更新"));
        QCOMPARE(controller.forecasts().size(), 3);
        QCOMPARE(controller.currentWeather().value(QStringLiteral("glyph")).toString(), aiomon::services::iconGlyph(QStringLiteral("100")));
        QCOMPARE(controller.currentWeather().value(QStringLiteral("windRow")).toInt(), 10);
        QCOMPARE(controller.currentWeather().value(QStringLiteral("windColumn")).toInt(), 3);
        QCOMPARE(controller.currentWeather().value(QStringLiteral("power")).toString(), QStringLiteral("2-3"));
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
        auto *footer = get(QStringLiteral("weather-footer"));
        auto *city = get(QStringLiteral("weather-city"));
        auto *updated = get(QStringLiteral("weather-updated"));
        auto *brand = get(QStringLiteral("footer-brand"));
        auto *current = get(QStringLiteral("weather-current"));
        auto *calendarHeader = get(QStringLiteral("calendar-header"));
        QVERIFY(footer); QVERIFY(city); QVERIFY(updated); QVERIFY(brand); QVERIFY(current); QVERIFY(calendarHeader);
        QVERIFY(!get(QStringLiteral("settings-open-button")));
        auto *clockFace = get(QStringLiteral("clock-face"));
        QVERIFY(clockFace);
        QCOMPARE(clockFace->position(), QPointF(24, 12));
        QCOMPARE(clockFace->size(), QSizeF(152, 152));
        QCOMPARE(footer->position(), QPointF(218, 473));
        QCOMPARE(footer->size(), QSizeF(264, 16));
        QCOMPARE(city->position(), QPointF(218, 21));
        QCOMPARE(city->height(), calendarHeader->height());
        QCOMPARE(city->property("text").toString(), config.cityName);
        QVERIFY(!city->property("truncated").toBool());
        QCOMPARE(qvariant_cast<QFont>(city->property("font")).pixelSize(), 24);
        QTRY_COMPARE(calendarHeader->x() + calendarHeader->width(), 482.0);
        QVERIFY(city->x() + city->width() < calendarHeader->x());
        QVERIFY(!get(QStringLiteral("calendar-today")));
        QCOMPARE(updated->property("text").toString(), controller.weatherUpdatedText());
        QVERIFY(!updated->property("truncated").toBool());
        QCOMPARE(updated->position(), QPointF(0, 0));
        QCOMPARE(updated->parentItem(), footer);
        QCOMPARE(brand->parentItem(), footer);
        QCOMPARE(brand->property("text").toString(), QStringLiteral("Aiomon@devymex"));
        QCOMPARE(updated->height(), brand->height());
        QVERIFY(!brand->property("truncated").toBool());
        QTRY_COMPARE(brand->x() + brand->width(), footer->width());
        QTRY_COMPARE(brand->x() - (updated->x() + updated->width()), 8.0);
        QVERIFY(footer->y() + footer->height() < 502);
        QCOMPARE(current->position(), QPointF(217, 266));
        auto *divider = get(QStringLiteral("weather-divider"));
        auto *curve = get(QStringLiteral("weather-hourly-curve"));
        auto *cursor = get(QStringLiteral("weather-hourly-cursor"));
        auto *hourEnd = get(QStringLiteral("weather-hourly-end"));
        QVERIFY(divider); QVERIFY(curve); QVERIFY(cursor); QVERIFY(hourEnd);
        QCOMPARE(divider->position(), QPointF(282.5, 267));
        QCOMPARE(curve->position(), QPointF(218, 361));
        QCOMPARE(cursor->y(), curve->y());
        QCOMPARE(hourEnd->position(), QPointF(471, 340));
        QVERIFY(curve->y() + curve->height() < footer->y());
        const auto checkNoTitle = [](QQuickItem *item, const auto &self) -> bool {
            const auto text = item->property("text").toString();
            if (text == QStringLiteral("拾日") || text == QStringLiteral("CLOCK / SYSTEM")
                || text == QStringLiteral("CALENDAR") || text == QStringLiteral("演示数据 · DEMO")) return false;
            for (auto *child : item->childItems())
                if (!self(child, self)) return false;
            return true;
        };
        QVERIFY(checkNoTitle(window->contentItem(), checkNoTitle));
        const auto checkWind = [&](QQuickItem *slot, int column, int row, qreal size = 22) {
            auto *icon = find(slot, QStringLiteral("wind-icon"), find);
            QVERIFY(icon);
        QTRY_COMPARE(icon->property("status").toInt(), 1);
            QCOMPARE(icon->property("column").toInt(), column);
            QCOMPARE(icon->property("row").toInt(), row);
            QCOMPARE(icon->property("source").toUrl(), QUrl(QStringLiteral("qrc:/assets/weather/wind-atlas.png")));
            QCOMPARE(icon->size(), QSizeF(size, size));
        };
        checkWind(current, 3, 10);
        for (const auto &forecast : controller.forecasts()) {
            const auto tooltip = forecast.toMap().value(QStringLiteral("tooltip")).toString();
            QVERIFY(!tooltip.contains(QStringLiteral("已更新")));
            QVERIFY(!tooltip.contains(QStringLiteral("和风天气")));
        }
        for (int i = 0; i < 3; ++i) {
            auto *forecast = get(QStringLiteral("weather-forecast-%1").arg(i));
            QVERIFY(forecast);
            QCOMPARE(forecast->position(), QPointF(292 + i * 65, current->y()));
            QCOMPARE(forecast->size(), current->size());
            checkWind(forecast, 3, 10);
        }
        for (int i = 0; i < 12; ++i) {
            auto *hour = get(QStringLiteral("weather-hourly-%1").arg(i));
            QVERIFY(hour);
            QCOMPARE(hour->position(), QPointF(207 + i * 22, 340));
            QVERIFY(current->y() + current->height() <= hour->y());
            QVERIFY(hour->y() + hour->height() < footer->y());
            const bool valid = controller.hours()[i].toMap().value(QStringLiteral("valid")).toBool();
            checkWind(hour, valid ? 3 : 18, valid ? 10 : 18, 22 * 0.7);
            auto *icon = find(hour, QStringLiteral("wind-icon"), find);
            QVERIFY(icon);
            const auto tooltip = controller.hours()[i].toMap().value(QStringLiteral("tooltip")).toString();
            QVERIFY(!tooltip.contains(QStringLiteral("已获取预报")));
            QVERIFY(!tooltip.contains(QStringLiteral("已更新")));
            QCOMPARE(icon->position() + QPointF(icon->width() / 2, icon->height() / 2), QPointF(11, 105));
            if (valid) {
                QVariant pointY;
                QVERIFY(QMetaObject::invokeMethod(curve, "pointY", Q_RETURN_ARG(QVariant, pointY),
                    Q_ARG(QVariant, controller.hours()[i].toMap().value(QStringLiteral("temp")))));
                QVERIFY(pointY.toDouble() >= 5 && pointY.toDouble() <= 24);
            }
        }
        auto *firstDay = get(QStringLiteral("calendar-day-0"));
        QVERIFY(firstDay); QCOMPARE(firstDay->position(), QPointF(217, 81));
        auto *lastDay = get(QStringLiteral("calendar-day-41"));
        QVERIFY(lastDay);
        QVERIFY(lastDay->y() + lastDay->height() < current->y());
        QCOMPARE(window->size(), QSize(500, 502));
        QVERIFY(QMetaObject::invokeMethod(window, "openSettings"));
        auto *settingsWindow = window->findChild<QQuickWindow *>(QStringLiteral("aiomon-settings"));
        QVERIFY(settingsWindow);
        QTRY_VERIFY(settingsWindow->isVisible());
        settingsWindow->close();
        QTRY_VERIFY(!settingsWindow->isVisible());
        QTest::qWait(150);
        const QString preview = qEnvironmentVariable("AIOMON_WEATHER_PREVIEW");
        if (!preview.isEmpty()) QVERIFY(window->grabWindow().save(preview));
        for (double scale : {1.25, 1.5, 2.0}) {
            controller.setPanelScale(scale);
            QTRY_COMPARE(window->size(), QSize(qRound(500 * scale), qRound(502 * scale)));
            QVERIFY(!updated->property("truncated").toBool());
            QVERIFY(!brand->property("truncated").toBool());
            QCOMPARE(current->position(), QPointF(217, 266));
            QCOMPARE(footer->position(), QPointF(218, 473));
            QVERIFY(updated->mapRectToScene(updated->boundingRect()).right()
                < brand->mapRectToScene(brand->boundingRect()).left());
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
    void timestampRefreshesWeatherAndBrowsedYearHolidays()
    {
        class RecordingHttp final : public aiomon::services::HttpClient {
        public:
            explicit RecordingHttp(aiomon::services::DataService::Now now) : demo(std::move(now)) {}
            QList<QUrl> calls;
            int completed = 0;
            aiomon::app::DemoHttp demo;
            void get(const QUrl &url, const QByteArray &key, QObject *context, aiomon::services::HttpDone done) override
            {
                calls.append(url);
                auto finish = [this, done = std::move(done)](aiomon::services::HttpResult result) {
                    done(std::move(result));
                    ++completed;
                };
                demo.get(url, key, context, std::move(finish));
            }
        };
        QTemporaryDir dir;
        const auto paths = aiomon::services::makeAppPaths(dir.path());
        QString error;
        QVERIFY(aiomon::services::ensureDataDirectories(paths, &error));
        auto now = QDateTime::fromString("2026-12-24T10:00:00Z", Qt::ISODate);
        auto clock = [&] { return now; };
        RecordingHttp http(clock);
        auto config = aiomon::services::defaultConfig();
        config.qWeatherHost = QStringLiteral("demo.re.qweatherapi.com");
        aiomon::services::Credentials fake{QStringLiteral("fake-refresh-test"), QStringLiteral("refresh")};
        QVERIFY(aiomon::services::writeCredentials(paths.credentialsFile, fake, &error));
        DashboardController controller(config.cityName, nullptr,
            [] { return std::make_unique<aiomon::app::DemoCollector>(); }, true, clock);
        controller.initialize(paths, config, &http);
        QTRY_COMPARE(http.completed, 5); // Includes the synthetic demo city lookup.
        controller.checkUpdates();
        QCOMPARE(http.calls.size(), 5); // Automatic checks reuse the holiday cache.
        controller.moveMonth(12);
        QTRY_COMPARE(http.completed, 6);
        QCOMPARE(http.calls.last().path(), QStringLiteral("/api/holiday/year/2027/"));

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
        QVERIFY(QMetaObject::invokeMethod(window, "openSettings"));
        auto *settings = window->findChild<QQuickWindow *>(QStringLiteral("aiomon-settings"));
        QVERIFY(settings);
        QVERIFY(QTest::qWaitForWindowExposed(settings));
        QVERIFY(!settings->findChild<QQuickItem *>(QStringLiteral("settings-refresh-button")));
        auto *closeButton = settings->findChild<QQuickItem *>(QStringLiteral("settings-close-button"));
        auto *alwaysOnTop = settings->findChild<QQuickItem *>(QStringLiteral("settings-always-on-top"));
        QVERIFY(closeButton); QVERIFY(alwaysOnTop);
        QCOMPARE(settings->modality(), Qt::WindowModal);
        QVERIFY(settings->flags().testFlag(Qt::WindowStaysOnTopHint));
        QVERIFY(!(settings->flags() & Qt::WindowMinimizeButtonHint));
        QVERIFY(!(settings->flags() & Qt::WindowMaximizeButtonHint));
        QCOMPARE(settings->minimumWidth(), settings->maximumWidth());
        QCOMPARE(settings->minimumHeight(), settings->maximumHeight());
        const auto initialSettingsFlags = settings->flags();
        QVERIFY(alwaysOnTop->setProperty("checked", true));
        QTRY_VERIFY(settings->isVisible());
        QVERIFY(alwaysOnTop->setProperty("checked", false));
        QTRY_VERIFY(settings->isVisible());
        QCOMPARE(settings->flags(), initialSettingsFlags);
        QStringList actions;
        for (auto *item : closeButton->parentItem()->childItems()) {
            const auto text = item->property("text").toString();
            if (!text.isEmpty()) actions.append(text);
        }
        QCOMPARE(actions, (QStringList{QStringLiteral("关闭")}));
        QTRY_COMPARE(closeButton->mapToScene(QPointF(closeButton->width(), 0)).x(), 480);
        QTest::mouseClick(settings, Qt::LeftButton, Qt::NoModifier,
            closeButton->mapToScene(QPointF(closeButton->width() / 2, closeButton->height() / 2)).toPoint());
        QTRY_VERIFY(!settings->isVisible());
        auto *updated = window->findChild<QQuickItem *>(QStringLiteral("weather-updated"));
        auto *refreshArea = window->findChild<QQuickItem *>(QStringLiteral("weather-refresh-area"));
        auto *brand = window->findChild<QQuickItem *>(QStringLiteral("footer-brand"));
        QVERIFY(updated); QVERIFY(refreshArea); QVERIFY(brand);
        QCOMPARE(refreshArea->parentItem(), updated);
        QCOMPARE(refreshArea->size(), updated->size());
        QCOMPARE(refreshArea->property("cursorShape").toInt(), int(Qt::PointingHandCursor));
        QVERIFY(!refreshArea->mapRectToScene(refreshArea->boundingRect()).intersects(brand->mapRectToScene(brand->boundingRect())));
        QSignalSpy moves(&controller, &DashboardController::moveRequested);
        const auto clickUpdated = [&] {
            QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                updated->mapToScene(QPointF(updated->width() / 2, updated->height() / 2)).toPoint());
        };
        clickUpdated();
        QTRY_COMPARE(http.completed, 10);
        QVERIFY(moves.isEmpty());
        QCOMPARE(http.calls[6].path(), QStringLiteral("/api/holiday/year/2027/"));
        QVERIFY(http.calls[7].path().contains(QStringLiteral("/daily/")));
        QVERIFY(http.calls[8].path().contains(QStringLiteral("/hourly/")));
        QVERIFY(http.calls[9].path().contains(QStringLiteral("/current/")));
        // Manual refresh bypasses the local weather hour; automatic checks do not.
        controller.checkUpdates();
        QCOMPARE(http.calls.size(), 10);

        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
            brand->mapToScene(QPointF(brand->width() / 2, brand->height() / 2)).toPoint());
        QTest::mouseClick(window, Qt::RightButton, Qt::NoModifier,
            updated->mapToScene(QPointF(updated->width() / 2, updated->height() / 2)).toPoint());
        QCOMPARE(http.calls.size(), 10); // Only a left click on the timestamp refreshes.
        moves.clear();
        controller.setPanelScale(1.25);
        QTRY_COMPARE(window->width(), 625);
        clickUpdated();
        QTRY_COMPARE(http.completed, 14);
        controller.setPanelScale(1.5);
        QTRY_COMPARE(window->width(), 750);
        clickUpdated();
        QTRY_COMPARE(http.completed, 18);
        controller.setPanelScale(2.0);
        QTRY_COMPARE(window->width(), 1000);
        clickUpdated();
        QTRY_COMPARE(http.completed, 22);
        QCOMPARE(http.calls[18].path(), QStringLiteral("/api/holiday/year/2027/"));
        QVERIFY(moves.isEmpty()); // Timestamp clicks must not start moving the panel.
        QVERIFY(warnings.isEmpty());
        window->hide();
    }
    void requestFailuresShowOneDialogAndAllowImmediateRetry()
    {
        class ControlledHttp final : public aiomon::services::HttpClient {
        public:
            explicit ControlledHttp(aiomon::services::DataService::Now now) : demo(std::move(now)) {}
            aiomon::app::DemoHttp demo;
            bool deferred = false;
            int calls = 0;
            QList<aiomon::services::HttpDone> pending;
            void get(const QUrl &url, const QByteArray &key, QObject *context, aiomon::services::HttpDone done) override
            {
                ++calls;
                if (deferred) pending.append(std::move(done));
                else demo.get(url, key, context, std::move(done));
            }
            void finish(int index, int status, const QByteArray &retry = {})
            {
                auto done = std::move(pending[index]);
                done({status, "not-json fake-ui-secret", retry, status == 0 ? QStringLiteral("fake-ui-secret") : QString()});
            }
        };
        QTemporaryDir dir; const auto paths = aiomon::services::makeAppPaths(dir.path());
        QString error; QVERIFY(aiomon::services::ensureDataDirectories(paths, &error));
        auto config = aiomon::services::defaultConfig(); config.qWeatherHost = QStringLiteral("fake.re.qweatherapi.com");
        aiomon::services::Credentials key{QStringLiteral("fake-ui-secret"), QStringLiteral("error-dialog")};
        QVERIFY(aiomon::services::writeCredentials(paths.credentialsFile, key, &error));
        auto now = QDateTime::fromString("2026-12-24T10:00:00Z", Qt::ISODate);
        auto clock = [&] { return now; };
        ControlledHttp http(clock);
        DashboardController controller(config.cityName, nullptr,
            [] { return std::make_unique<aiomon::app::DemoCollector>(); }, false, clock);
        QSignalSpy errors(&controller, &DashboardController::dataError);
        QSignalSpy quits(&controller, &DashboardController::quitRequested);
        controller.initialize(paths, config, &http);
        QTRY_COMPARE(controller.currentWeather().value(QStringLiteral("temperature")).toString(), QStringLiteral("13°"));
        const auto oldUpdated = controller.weatherUpdatedText();
        QQmlApplicationEngine engine;
        engine.setInitialProperties({{QStringLiteral("dashboard"), QVariant::fromValue(&controller)},
            {QStringLiteral("desktopIsWindows"), QOperatingSystemVersion::currentType() == QOperatingSystemVersion::Windows}});
        QSignalSpy warnings(&engine, &QQmlEngine::warnings);
        engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
        QCOMPARE(engine.rootObjects().size(), 1);
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first()); QVERIFY(window);
        window->show(); QVERIFY(QTest::qWaitForWindowExposed(window));
        auto *updated = window->findChild<QQuickItem *>(QStringLiteral("weather-updated"));
        auto *dialog = window->findChild<QQuickWindow *>(QStringLiteral("request-error-dialog"));
        QVERIFY(updated); QVERIFY(dialog);
        auto *errorText = dialog->findChild<QQuickItem *>(QStringLiteral("request-error-text"));
        auto *errorClose = dialog->findChild<QQuickItem *>(QStringLiteral("request-error-close"));
        QVERIFY(errorText); QVERIFY(errorClose);
        const auto clickUpdated = [&] {
            QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                updated->mapToScene(QPointF(updated->width() / 2, updated->height() / 2)).toPoint());
        };
        const auto dismiss = [&] {
            QTest::mouseClick(dialog, Qt::LeftButton, Qt::NoModifier,
                errorClose->mapToScene(QPointF(errorClose->width() / 2, errorClose->height() / 2)).toPoint());
        };
        http.deferred = true;
        clickUpdated(); QCOMPARE(http.calls, 8);
        clickUpdated(); QCOMPARE(http.calls, 8); // Repeated clicks cannot overlap a running batch.
        http.finish(0, 503); http.finish(1, 401); http.finish(2, 0);
        QCoreApplication::processEvents(); QVERIFY(!dialog->isVisible());
        http.finish(3, 200); // Invalid JSON is also a reported failure.
        QTRY_VERIFY(dialog->isVisible()); QCOMPARE(errors.size(), 1);
        QCOMPARE(dialog->modality(), Qt::WindowModal);
        QCOMPARE(dialog->transientParent(), window);
        QVERIFY(dialog->flags().testFlag(Qt::WindowStaysOnTopHint));
        QCOMPARE(errorText->property("textFormat").toInt(), int(Qt::PlainText));
        const auto message = errorText->property("text").toString();
        for (const auto &label : {"节假日", "三日预报", "小时预报", "当前天气"}) QVERIFY(message.contains(QString::fromUtf8(label)));
        QVERIFY(message.contains(QStringLiteral("HTTP 503"))); QVERIFY(message.contains(QStringLiteral("HTTP 401")));
        QVERIFY(message.contains(QStringLiteral("网络"))); QVERIFY(message.contains(QStringLiteral("JSON")));
        QVERIFY(!message.contains(key.key));
        QCOMPARE(controller.weatherUpdatedText(), oldUpdated);
        QCOMPARE(controller.currentWeather().value(QStringLiteral("temperature")).toString(), QStringLiteral("13°"));
        dismiss(); QTRY_VERIFY(!dialog->isVisible()); QVERIFY(quits.isEmpty());
        http.deferred = false; now = now.addSecs(1);
        clickUpdated(); QCOMPARE(http.calls, 12);
        QTRY_VERIFY(controller.weatherUpdatedText() != oldUpdated); QVERIFY(!dialog->isVisible());
        http.deferred = true;
        clickUpdated(); QCOMPARE(http.calls, 16);
        for (int i = 4; i < 8; ++i) http.finish(i, 429, "120");
        QTRY_VERIFY(dialog->isVisible()); QCOMPARE(errors.size(), 2);
        QVERIFY(errorText->property("text").toString().contains(QStringLiteral("HTTP 429")));
        QVERIFY(errorText->property("text").toString().contains(QStringLiteral("后重试")));
        dismiss(); QTRY_VERIFY(!dialog->isVisible());
        clickUpdated(); QCOMPARE(http.calls, 16); // Explicit Retry-After is respected, with feedback instead of silence.
        QTRY_VERIFY(dialog->isVisible()); QCOMPARE(errors.size(), 3);
        QVERIFY(errorText->property("text").toString().contains(QStringLiteral("服务器要求等待")));
        dialog->requestActivate(); QVERIFY(QTest::qWaitForWindowActive(dialog));
        QTest::keyClick(dialog, Qt::Key_Escape); QTRY_VERIFY(!dialog->isVisible()); QVERIFY(quits.isEmpty());
        now = now.addSecs(3601);
        controller.checkUpdates(); QCOMPARE(http.calls, 19); // Background weather failures also surface.
        for (int i = 8; i < 11; ++i) http.finish(i, 503);
        QTRY_VERIFY(dialog->isVisible()); QCOMPARE(errors.size(), 4);
        dismiss(); QTRY_VERIFY(!dialog->isVisible());
        QVERIFY(QMetaObject::invokeMethod(window, "openSettings"));
        auto *settings = window->findChild<QQuickWindow *>(QStringLiteral("aiomon-settings")); QVERIFY(settings);
        QVERIFY(QTest::qWaitForWindowExposed(settings));
        auto *lookup = settings->findChild<QQuickItem *>(QStringLiteral("settings-city-lookup")); QVERIFY(lookup);
        QTest::mouseClick(settings, Qt::LeftButton, Qt::NoModifier,
            lookup->mapToScene(QPointF(lookup->width() / 2, lookup->height() / 2)).toPoint());
        QCOMPARE(http.calls, 20); http.finish(11, 503);
        QTRY_VERIFY(dialog->isVisible()); QCOMPARE(errors.size(), 5);
        QCOMPARE(dialog->transientParent(), settings);
        QVERIFY(errorText->property("text").toString().contains(QStringLiteral("地名查询")));
        dismiss(); QTRY_VERIFY(!dialog->isVisible());
        settings->hide(); window->hide(); QVERIFY(warnings.isEmpty()); QVERIFY(quits.isEmpty());
    }
    void settingsCityLookup_data()
    {
        QTest::addColumn<QString>("trigger");
        for (const auto &trigger : {"button", "close", "esc", "titlebar"})
            QTest::newRow(trigger) << QString::fromLatin1(trigger);
    }
    void settingsCityLookup()
    {
        QFETCH(QString, trigger);
        class LookupHttp final : public aiomon::services::HttpClient {
        public:
            aiomon::app::DemoHttp demo;
            QList<QUrl> queries;
            aiomon::services::HttpDone pending;
            void get(const QUrl &url, const QByteArray &key, QObject *context, aiomon::services::HttpDone done) override
            {
                if (url.path() == QStringLiteral("/geo/v2/city/lookup")) {
                    queries.append(url); pending = std::move(done);
                } else demo.get(url, key, context, std::move(done));
            }
            void finish(bool success = true)
            {
                const QJsonObject response{{"code", "200"}, {"location", QJsonArray{QJsonObject{{"name", "黄浦"}, {"adm2", "上海"}}}}};
                auto done = std::move(pending);
                done({success ? 200 : 503, QJsonDocument(response).toJson(), {}, {}});
            }
        };
        QTemporaryDir dir; const auto paths = aiomon::services::makeAppPaths(dir.path());
        QString error; QVERIFY(aiomon::services::ensureDataDirectories(paths, &error));
        auto config = aiomon::services::defaultConfig(); config.qWeatherHost = QStringLiteral("fake.re.qweatherapi.com");
        config.cityName = QStringLiteral("旧的手工地名");
        aiomon::services::Credentials fake{QStringLiteral("fake-city-ui"), QStringLiteral("city-ui")};
        QVERIFY(aiomon::services::writeCredentials(paths.credentialsFile, fake, &error));
        auto now = QDateTime::fromString("2026-12-24T10:00:00Z", Qt::ISODate);
        LookupHttp http;
        DashboardController controller(config.cityName, nullptr,
            [] { return std::make_unique<aiomon::app::DemoCollector>(); }, false, [&] { return now; });
        controller.initialize(paths, config, &http);
        QCOMPARE(controller.cityName(), QStringLiteral("—"));
        QQmlApplicationEngine engine;
        engine.setInitialProperties({{QStringLiteral("dashboard"), QVariant::fromValue(&controller)},
            {QStringLiteral("desktopIsWindows"), QOperatingSystemVersion::currentType() == QOperatingSystemVersion::Windows}});
        QSignalSpy warnings(&engine, &QQmlEngine::warnings);
        engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
        QCOMPARE(engine.rootObjects().size(), 1);
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first()); QVERIFY(window);
        window->show(); QVERIFY(QTest::qWaitForWindowExposed(window));
        QVERIFY(QMetaObject::invokeMethod(window, "openSettings"));
        auto *settings = window->findChild<QQuickWindow *>(QStringLiteral("aiomon-settings")); QVERIFY(settings);
        QVERIFY(QTest::qWaitForWindowExposed(settings));
        QVERIFY(!settings->findChild<QQuickItem *>(QStringLiteral("settings-city")));
        auto *longitude = settings->findChild<QQuickItem *>(QStringLiteral("settings-longitude"));
        auto *latitude = settings->findChild<QQuickItem *>(QStringLiteral("settings-latitude"));
        auto *lookup = settings->findChild<QQuickItem *>(QStringLiteral("settings-city-lookup"));
        auto *label = settings->findChild<QQuickItem *>(QStringLiteral("settings-city-label"));
        auto *close = settings->findChild<QQuickItem *>(QStringLiteral("settings-close-button"));
        auto *cityLabel = window->findChild<QQuickItem *>(QStringLiteral("weather-city"));
        QVERIFY(longitude); QVERIFY(latitude); QVERIFY(lookup); QVERIFY(label); QVERIFY(close); QVERIFY(cityLabel);
        QCOMPARE(lookup->property("text").toString(), QStringLiteral("获取地名"));
        QVERIFY(!label->property("echoMode").isValid()); // A Label, not an editable field.
        QTRY_COMPARE(longitude->mapToScene(QPointF()).x(), 20);
        QVERIFY(longitude->x() + longitude->width() < latitude->x());
        QVERIFY(latitude->x() + latitude->width() < lookup->x());
        QVERIFY(lookup->x() + lookup->width() < label->x());
        QTRY_COMPARE(label->mapToScene(QPointF(label->width(), 0)).x(), 480);
        const auto click = [&](QQuickItem *item) {
            QTest::mouseClick(settings, Qt::LeftButton, Qt::NoModifier,
                item->mapToScene(QPointF(item->width() / 2, item->height() / 2)).toPoint());
        };
        longitude->setProperty("text", QStringLiteral("invalid"));
        click(lookup); QVERIFY(http.queries.isEmpty());
        longitude->setProperty("text", QStringLiteral("121.4737"));
        latitude->setProperty("text", QStringLiteral("31.2304"));
        if (trigger == QStringLiteral("button")) {
            click(lookup);
            QTRY_VERIFY(controller.cityLookupBusy()); QVERIFY(!lookup->isEnabled());
            QCOMPARE(label->property("text").toString(), QStringLiteral("正在获取地名…"));
            http.finish();
            QTRY_COMPARE(label->property("text").toString(), QStringLiteral("上海黄浦"));
            QVERIFY(lookup->isEnabled());
            click(close); // A successful explicit lookup must not be repeated on close.
        } else if (trigger == QStringLiteral("close")) click(close);
        else if (trigger == QStringLiteral("titlebar")) settings->close();
        else {
            settings->requestActivate(); QVERIFY(QTest::qWaitForWindowActive(settings));
            longitude->forceActiveFocus(); QTest::keyClick(settings, Qt::Key_Escape);
        }
        QTRY_VERIFY(!settings->isVisible());
        QCOMPARE(http.queries.size(), 1);
        QVERIFY(http.queries.first().query().contains(QStringLiteral("121.47,31.23")));
        if (trigger != QStringLiteral("button")) {
            QVERIFY(controller.cityLookupBusy()); http.finish(); // Completion after the settings window is hidden.
        }
        QTRY_COMPARE(cityLabel->property("text").toString(), QStringLiteral("上海黄浦"));
        QCOMPARE(aiomon::services::readConfig(paths.configFile, &error).longitude, 121.4737);
        QVERIFY(QMetaObject::invokeMethod(window, "openSettings"));
        QVERIFY(QTest::qWaitForWindowExposed(settings));
        QCOMPARE(label->property("text").toString(), QStringLiteral("上海黄浦"));
        click(close); QCOMPARE(http.queries.size(), 1);
        // A new coordinate invalidates the displayed name and triggers a new lookup on close.
        now = now.addSecs(60);
        QVERIFY(QMetaObject::invokeMethod(window, "openSettings"));
        QVERIFY(QTest::qWaitForWindowExposed(settings));
        latitude->setProperty("text", QStringLiteral("31.24")); click(close);
        QCOMPARE(http.queries.size(), 2); QCOMPARE(controller.cityName(), QStringLiteral("—"));
        http.finish(false);
        QVERIFY(!controller.cityLookupBusy()); QVERIFY(controller.cityLookupMessage().contains(QStringLiteral("HTTP 503")));
        QCOMPARE(controller.cityName(), QStringLiteral("—"));
        auto *errorDialog = window->findChild<QQuickWindow *>(QStringLiteral("request-error-dialog"));
        QVERIFY(errorDialog); QTRY_VERIFY(errorDialog->isVisible());
        QVERIFY(errorDialog->property("message").toString().contains(QStringLiteral("地名查询")));
        QCOMPARE(errorDialog->transientParent(), window);
        errorDialog->close();
        QVERIFY(warnings.isEmpty()); window->hide();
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
        QCOMPARE(controller.cityName(), QStringLiteral("—")); // A supplied display name is ignored.
        QVERIFY(!controller.settings().contains(QStringLiteral("cityName")));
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
    void diskRateHasFixedSeparator_data()
    {
        QTest::addColumn<qulonglong>("readBytes");
        QTest::addColumn<qulonglong>("writeBytes");
        QTest::addColumn<bool>("valid");
        QTest::addColumn<QString>("readText");
        QTest::addColumn<QString>("writeText");
        QTest::newRow("example") << 224ULL * 1024 << 1258291ULL << true
            << QStringLiteral("224 KiB/s") << QStringLiteral("1.2 MiB/s");
        QTest::newRow("zero") << 0ULL << 0ULL << true
            << QStringLiteral("0 B/s") << QStringLiteral("0 B/s");
        QTest::newRow("wide") << 1073636966ULL << 1073636966ULL << true
            << QStringLiteral("1023.9 MiB/s") << QStringLiteral("1023.9 MiB/s");
        QTest::newRow("unavailable") << 224ULL * 1024 << 1258291ULL << false
            << QStringLiteral("—") << QStringLiteral("—");
    }
    void diskRateHasFixedSeparator()
    {
        QFETCH(qulonglong, readBytes);
        QFETCH(qulonglong, writeBytes);
        QFETCH(bool, valid);
        QFETCH(QString, readText);
        QFETCH(QString, writeText);
        class FixedCollector final : public aiomon::platform::SystemCollector {
        public:
            aiomon::platform::SystemSnapshot snapshot;
            aiomon::platform::SystemSnapshot sample() override { return snapshot; }
        };
        DashboardController controller(QStringLiteral("测试城市"), nullptr, [=] {
            auto collector = std::make_unique<FixedCollector>();
            collector->snapshot.disk.throughputStatus.valid = valid;
            collector->snapshot.disk.readBytesPerSecond = readBytes;
            collector->snapshot.disk.writeBytesPerSecond = writeBytes;
            return collector;
        });
        QTRY_COMPARE(controller.metrics().value(QStringLiteral("diskReadRate")).toString(), readText);
        QCOMPARE(controller.metrics().value(QStringLiteral("diskWriteRate")).toString(), writeText);
        QQmlApplicationEngine engine;
        engine.setInitialProperties({{QStringLiteral("dashboard"), QVariant::fromValue(&controller)},
            {QStringLiteral("desktopIsWindows"), QOperatingSystemVersion::currentType() == QOperatingSystemVersion::Windows}});
        QSignalSpy warnings(&engine, &QQmlEngine::warnings);
        engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
        QCOMPARE(engine.rootObjects().size(), 1);
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        auto *row = window->findChild<QQuickItem *>(QStringLiteral("disk-rate-row"));
        auto *label = window->findChild<QQuickItem *>(QStringLiteral("disk-rate-label"));
        auto *read = window->findChild<QQuickItem *>(QStringLiteral("disk-read-rate"));
        auto *separator = window->findChild<QQuickItem *>(QStringLiteral("disk-rate-separator"));
        auto *write = window->findChild<QQuickItem *>(QStringLiteral("disk-write-rate"));
        QVERIFY(row); QVERIFY(label); QVERIFY(read); QVERIFY(separator); QVERIFY(write);
        QCOMPARE(row->position(), QPointF(18, 386));
        QCOMPARE(label->position(), QPointF(0, 0));
        QCOMPARE(label->property("text").toString(), QStringLiteral("读写"));
        QCOMPARE(read->property("text").toString(), readText);
        QCOMPARE(write->property("text").toString(), writeText);
        QCOMPARE(separator->property("text").toString(), QStringLiteral("|"));
        QVERIFY(label->width() + 6 <= read->x());
        QVERIFY(read->implicitWidth() <= read->width());
        QVERIFY(read->x() + read->width() + 4 <= separator->x());
        QVERIFY(separator->x() + separator->width() + 4 <= write->x());
        QCOMPARE(write->x() + write->width(), row->width());
        const QFontMetricsF font(write->property("font").value<QFont>());
        QVERIFY(write->width() >= font.horizontalAdvance(QStringLiteral("XXX.X YiB/s")));
        const auto separatorPosition = separator->position();
        const auto writePosition = write->position();
        const auto writeWidth = write->width();
        for (const auto &text : {QStringLiteral("0 B/s"), QStringLiteral("1.2 MiB/s"),
                 QStringLiteral("1023.9 MiB/s"), QStringLiteral("999.9 YiB/s"), QStringLiteral("XXX.X YiB/s")}) {
            QVERIFY(write->setProperty("text", text));
            QVERIFY(write->implicitWidth() <= write->width());
            QCOMPARE(separator->position(), separatorPosition);
            QCOMPARE(write->position(), writePosition);
            QCOMPARE(write->width(), writeWidth);
        }
        QVERIFY(warnings.isEmpty());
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
        aiomon::app::DemoHttp http; // This interaction needs a successful offline holiday response, not an error modal.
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
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, QPoint(30, 372));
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
        QCOMPARE(controller.cityName(), QStringLiteral("—"));
        QVERIFY(!QFileInfo::exists(paths.configFile));
        QCOMPARE(aiomon::services::readCredentials(paths.credentialsFile, &error).key, QStringLiteral("fake-partial-save"));
        QVERIFY(error.isEmpty()); QVERIFY(controller.settings().value(QStringLiteral("keyConfigured")).toBool());
        lock.unlock();
        QVERIFY(controller.applySettings(values, {}, false));
        QCOMPARE(controller.cityName(), QStringLiteral("—"));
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
        QCOMPARE(window->height(), 502);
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
            QTRY_COMPARE(window->height(), qRound(502 * scale));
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
            auto *settings = window->findChild<QQuickWindow *>(QStringLiteral("aiomon-settings"));
            QVERIFY(settings);
            QVERIFY(QTest::qWaitForWindowExposed(settings));
            QVERIFY(settings->flags().testFlag(Qt::WindowTitleHint));
            QVERIFY(settings->flags().testFlag(Qt::WindowCloseButtonHint));
            QVERIFY(settings->flags().testFlag(Qt::WindowSystemMenuHint));
#ifdef Q_OS_WIN
            if (QGuiApplication::platformName() == QStringLiteral("windows")) {
                const auto style = GetWindowLongPtr(reinterpret_cast<HWND>(settings->winId()), GWL_STYLE);
                QVERIFY(!(style & WS_MINIMIZEBOX));
                QVERIFY(!(style & WS_MAXIMIZEBOX));
                QVERIFY(!(style & WS_THICKFRAME));
            }
#endif
            QCOMPARE(settings->minimumWidth(), settings->maximumWidth());
            QCOMPARE(settings->minimumHeight(), settings->maximumHeight());
            auto *closeButton = settings->findChild<QQuickItem *>(QStringLiteral("settings-close-button"));
            QVERIFY(closeButton);
            if (attempt == 0) {
                QVERIFY(QMetaObject::invokeMethod(closeButton, "click"));
            } else {
                settings->requestActivate();
                QVERIFY(QTest::qWaitForWindowActive(settings));
                if (attempt == 2) {
                    auto *longitude = settings->findChild<QQuickItem *>(QStringLiteral("settings-longitude"));
                    QVERIFY(longitude);
                    longitude->forceActiveFocus();
                    QVERIFY(longitude->hasActiveFocus());
                }
                QTest::keyClick(settings, Qt::Key_Escape);
            }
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
