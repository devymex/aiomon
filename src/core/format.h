#pragma once

#include <QString>

namespace aiomon::core {

QString formatBytes(qulonglong bytes);
QString formatRate(qulonglong bytesPerSecond);
QString formatPercent(double value);
QString safeDisplayText(const QString &text);

} // namespace aiomon::core

