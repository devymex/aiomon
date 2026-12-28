#pragma once

#include <QString>
#include <QtGlobal>
#include <optional>
#include <limits>

namespace aiomon::platform {

// A new identity, a reset, or a suspended/invalid interval breaks the curve.
class CounterRate {
public:
    std::optional<qulonglong> update(const QString &identity, qulonglong value, qint64 elapsedMs)
    {
        std::optional<qulonglong> result;
        if (ready_ && identity_ == identity && value >= previous_ && elapsedMs > 0 && elapsedMs <= 10000) {
            const auto rate = (value - previous_) * (1000.0L / elapsedMs);
            if (rate < static_cast<long double>(std::numeric_limits<qulonglong>::max())) result = static_cast<qulonglong>(rate);
        }
        identity_ = identity;
        previous_ = value;
        ready_ = true;
        return result;
    }
    void reset() { ready_ = false; }
private:
    bool ready_ = false;
    QString identity_;
    qulonglong previous_ = 0;
};

} // namespace aiomon::platform
