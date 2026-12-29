#pragma once
#include <QString>

namespace aiomon::services {
// Deliberately no free-form message/fields: paths, addresses, keys, response
// bodies and external exception strings cannot enter the log through this API.
enum class LogEvent { Started, Stopped, RequestStarted, RequestSucceeded, RequestFailed, StorageFailed };
enum class LogEndpoint { None, Holiday, Daily, Hourly, Current, City };
bool appendDiagnostic(const QString &path, LogEvent event, LogEndpoint endpoint = LogEndpoint::None, int httpStatus = 0);
} // namespace aiomon::services
