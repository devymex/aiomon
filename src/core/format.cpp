#include "core/format.h"

#include <QStringList>
#include <cmath>

namespace aiomon::core {

QString formatBytes(qulonglong bytes)
{
    static const QStringList units{QStringLiteral("B"), QStringLiteral("KiB"), QStringLiteral("MiB"),
                                   QStringLiteral("GiB"), QStringLiteral("TiB")};
    double value = static_cast<double>(bytes);
    int unit = 0;
    while (value >= 1024.0 && unit < units.size() - 1) {
        value /= 1024.0;
        ++unit;
    }
    return unit == 0 ? QStringLiteral("%1 %2").arg(static_cast<qulonglong>(value)).arg(units[unit])
                     : QStringLiteral("%1 %2").arg(value, 0, 'f', 1).arg(units[unit]);
}

QString formatRate(qulonglong bytesPerSecond)
{
    return formatBytes(bytesPerSecond) + QStringLiteral("/s");
}

QString formatPercent(double value)
{
    if (value < 0.0 || !std::isfinite(value))
        return QStringLiteral("—");
    return QStringLiteral("%1%").arg(qBound(0.0, value, 100.0), 0, 'f', 0);
}

QString safeDisplayText(const QString &text)
{
    QString result = text;
    for (qsizetype i = 0; i < result.size(); ++i) {
        if (result.at(i).category() == QChar::Other_Control)
            result[i] = QLatin1Char(' ');
    }
    return result;
}

} // namespace aiomon::core

