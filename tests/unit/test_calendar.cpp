#include "core/calendar.h"
#include "core/format.h"

#include <QtTest>
#include <algorithm>
#include <limits>

using namespace aiomon::core;

class CoreTest final : public QObject {
    Q_OBJECT

private slots:
    void allSupportedMonths()
    {
        for (int year = 1970; year <= 2099; ++year) {
            for (int month = 1; month <= 12; ++month) {
                const QDate first(year, month, 1);
                const auto grid = Calendar::buildGrid(first);
                QCOMPARE(grid.size(), 42);
                QCOMPARE(grid.first().date.dayOfWeek(), int(Qt::Monday));
                int currentCount = 0;
                for (int i = 0; i < grid.size(); ++i) {
                    QCOMPARE(grid[i].date, grid.first().date.addDays(i));
                    currentCount += grid[i].currentMonth ? 1 : 0;
                }
                QCOMPARE(currentCount, first.daysInMonth());
            }
        }
    }

    void bounds()
    {
        QVERIFY(Calendar::buildGrid(QDate()).isEmpty());
        QVERIFY(Calendar::buildGrid(QDate(1969, 12, 1)).isEmpty());
        QVERIFY(!Calendar::shiftMonth(QDate(1970, 1, 1), -1).isValid());
        QVERIFY(!Calendar::shiftMonth(QDate(2099, 12, 1), 1).isValid());
        QCOMPARE(Calendar::shiftMonth(QDate(2024, 1, 31), 1), QDate(2024, 2, 1));
        QVERIFY(Calendar::buildGrid(QDate(1970, 1, 1)).first().date.year() == 1969);
        QVERIFY(Calendar::buildGrid(QDate(2099, 12, 1)).last().date.year() == 2100);
    }
    void leapYearAndGrid()
    {
        QCOMPARE(QDate(2024, 2, 1).daysInMonth(), 29);
        const auto grid = Calendar::buildGrid(QDate(2024, 2, 1));
        QCOMPARE(grid.size(), 42);
        QCOMPARE(grid.first().date, QDate(2024, 1, 29));
        QCOMPARE(grid.at(31).date, QDate(2024, 2, 29));
        QCOMPARE(grid.last().date, QDate(2024, 3, 10));
    }

    void holidayOverridesWeekend()
    {
        const QVector<HolidayEntry> holidays{{QDate(2024, 2, 18), HolidayKind::Workday, QStringLiteral("春节")}};
        const auto grid = Calendar::buildGrid(QDate(2024, 2, 1), holidays);
        const auto it = std::find_if(grid.cbegin(), grid.cend(), [](const CalendarCell &cell) {
            return cell.date == QDate(2024, 2, 18);
        });
        QVERIFY(it != grid.cend());
        QCOMPARE(it->kind, HolidayKind::Workday);
        QCOMPARE(Calendar::holidayDescription(*it, true), QStringLiteral("春节 · 调休上班"));
    }

    void formatValues()
    {
        QCOMPARE(formatBytes(1024), QStringLiteral("1.0 KiB"));
        QCOMPARE(formatBytes(1024ULL * 1024ULL), QStringLiteral("1.0 MiB"));
        QCOMPARE(formatRate(2048), QStringLiteral("2.0 KiB/s"));
        QCOMPARE(formatPercent(37.4), QStringLiteral("37%"));
        QCOMPARE(formatPercent(-1), QStringLiteral("—"));
        QCOMPARE(formatPercent(std::numeric_limits<double>::infinity()), QStringLiteral("—"));
        QCOMPARE(formatPercent(std::numeric_limits<double>::quiet_NaN()), QStringLiteral("—"));
    }
};

QTEST_GUILESS_MAIN(CoreTest)
#include "test_calendar.moc"

