#include "services/diagnostic_log.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>

namespace aiomon::services {
bool appendDiagnostic(const QString &path, LogEvent event, LogEndpoint endpoint, int httpStatus)
{
    constexpr qint64 MaxSize = 256 * 1024;
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) return false;
    QLockFile lock(path + QStringLiteral(".lock"));
    if (!lock.tryLock(0) || QFileInfo(path).isSymLink() || QFileInfo(path + QStringLiteral(".1")).isSymLink()) return false;
    const char *events[] = {"started", "stopped", "request-started", "request-succeeded", "request-failed", "storage-failed"};
    const char *endpoints[] = {"none", "holiday", "daily", "hourly", "current", "city"};
    const auto bytes = QJsonDocument(QJsonObject{{QStringLiteral("time"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate)},
        {QStringLiteral("event"), QString::fromLatin1(events[static_cast<int>(event)])},
        {QStringLiteral("endpoint"), QString::fromLatin1(endpoints[static_cast<int>(endpoint)])},
        {QStringLiteral("httpStatus"), qBound(0, httpStatus, 599)}}).toJson(QJsonDocument::Compact) + '\n';
    QFile file(path);
    if (file.exists() && file.size() + bytes.size() > MaxSize) {
        const auto backup = path + QStringLiteral(".1");
        if (QFile::exists(backup) && !QFile::remove(backup)) return false;
        if (!file.rename(backup)) return false;
        file.setFileName(path);
    }
    if (!file.open(QIODevice::WriteOnly | QIODevice::Append)) return false;
    if (!file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner)) return false;
    return file.write(bytes) == bytes.size();
}
} // namespace aiomon::services
