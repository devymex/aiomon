#include "core/calendar.h"

#include <QHash>

namespace aiomon::core {

bool Calendar::isSupportedYear(int year)
{
    return year >= 1970 && year <= 2099;
}

QDate Calendar::shiftMonth(const QDate &date, int delta)
{
    if (!date.isValid() || !isSupportedYear(date.year()))
        return {};
    const QDate shifted = QDate(date.year(), date.month(), 1).addMonths(delta);
    return shifted.isValid() && isSupportedYear(shifted.year()) ? shifted : QDate{};
}

QVector<CalendarCell> Calendar::buildGrid(const QDate &month, const QVector<HolidayEntry> &holidays)
{
    QVector<CalendarCell> result;
    if (!month.isValid() || !isSupportedYear(month.year()))
        return result;

    QHash<QDate, HolidayEntry> indexed;
    for (const HolidayEntry &entry : holidays)
        if (entry.date.isValid())
            indexed.insert(entry.date, entry);

    const QDate first(month.year(), month.month(), 1);
    const int mondayOffset = first.dayOfWeek() - 1;
    const QDate start = first.addDays(-mondayOffset);
    result.reserve(42);
    for (int i = 0; i < 42; ++i) {
        const QDate date = start.addDays(i);
        const HolidayEntry entry = indexed.value(date);
        HolidayKind kind = entry.kind;
        if (kind == HolidayKind::None && date.dayOfWeek() >= Qt::Saturday)
            kind = HolidayKind::Weekend;
        result.push_back({date, date.year() == month.year() && date.month() == month.month(),
                          kind, entry.name});
    }
    return result;
}

QString Calendar::holidayDescription(const CalendarCell &cell, bool yearKnown)
{
    if (!cell.holidayName.isEmpty())
        return cell.kind == HolidayKind::Workday ? cell.holidayName + QStringLiteral(" · 调休上班")
                                                  : cell.holidayName + QStringLiteral(" · 放假");
    if (!yearKnown)
        return QStringLiteral("假期安排待更新 · 暂按普通周历显示");
    if (cell.kind == HolidayKind::Weekend)
        return QStringLiteral("周末休息");
    return QStringLiteral("工作日");
}

} // namespace aiomon::core

