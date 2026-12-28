#pragma once

#include <QDate>
#include <QString>
#include <QVector>

namespace aiomon::core {

enum class HolidayKind { None, Weekend, Holiday, Workday };

struct HolidayEntry {
    QDate date;
    HolidayKind kind = HolidayKind::None;
    QString name;
};

struct CalendarCell {
    QDate date;
    bool currentMonth = false;
    HolidayKind kind = HolidayKind::None;
    QString holidayName;
};

class Calendar final {
public:
    static bool isSupportedYear(int year);
    static QDate shiftMonth(const QDate &date, int delta);
    static QVector<CalendarCell> buildGrid(const QDate &month, const QVector<HolidayEntry> &holidays = {});
    static QString holidayDescription(const CalendarCell &cell, bool yearKnown);
};

} // namespace aiomon::core

