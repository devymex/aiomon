#pragma once

#include <QStringList>
#include <QRegularExpression>
#include <limits>

namespace aiomon::platform {

inline QString defaultRouteInterface(const QString &ipv4, const QString &ipv6, const QStringList &eligible = {})
{
    QString selected;
    qulonglong metric = std::numeric_limits<qulonglong>::max();
    const QRegularExpression whitespace(QStringLiteral("\\s+"));
    for (const auto &line : ipv4.split(QLatin1Char('\n'))) {
        const auto f = line.simplified().split(QLatin1Char(' '));
        if (f.size() < 8 || f[1] != QStringLiteral("00000000") || f[7] != QStringLiteral("00000000")) continue;
        bool ok = false;
        const auto candidate = f[6].toULongLong(&ok);
        const auto flags = f[3].toUInt(nullptr, 16);
        if (ok && (flags & 1) && !(flags & 0x200) && (eligible.isEmpty() || eligible.contains(f[0]))
            && candidate < metric) { metric = candidate; selected = f[0]; }
    }
    for (const auto &line : ipv6.split(QLatin1Char('\n'))) {
        const auto f = line.split(whitespace, Qt::SkipEmptyParts);
        if (f.size() < 10 || f[0] != QString(32, QLatin1Char('0')) || f[1] != QStringLiteral("00") || f[3] != QStringLiteral("00")) continue;
        bool ok = false;
        const auto candidate = f[5].toULongLong(&ok, 16);
        const auto flags = f[8].toUInt(nullptr, 16);
        if (ok && (flags & 1) && !(flags & 0x200) && (eligible.isEmpty() || eligible.contains(f[9]))
            && candidate < metric) { metric = candidate; selected = f[9]; }
    }
    return selected;
}

} // namespace aiomon::platform
