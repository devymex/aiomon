#include "core/wind_icon.h"

#include <QRegularExpression>
#include <QStringList>

namespace aiomon::core {

WindIconCell windIconCell(const QString &compass, const QString &power)
{
    static const QStringList directions = QStringLiteral(
        "n nne ne ene e ese se sse s ssw sw wsw w wnw nw nnw none vrb").split(QLatin1Char(' '));
    static const QRegularExpression grade(QStringLiteral(
        "^(?:([0-9]{1,2})\\s*[-–—~～]\\s*)?([0-9]{1,2})(?:\\s*级)?$"));
    WindIconCell result;
    const auto direction = directions.indexOf(compass.trimmed().toLower());
    if (direction >= 0) result.row = static_cast<int>(direction);
    const auto match = grade.match(power.trimmed());
    if (!match.hasMatch()) return result;
    const int upper = match.captured(2).toInt();
    const int lower = match.captured(1).isEmpty() ? upper : match.captured(1).toInt();
    if (lower <= upper && upper <= 17) result.column = upper;
    return result;
}

} // namespace aiomon::core
