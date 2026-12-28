#include "services/app_paths.h"

#include <QStandardPaths>
#include <QFileInfo>

namespace aiomon::services {

AppPaths makeAppPaths(const QString &overrideDataDir)
{
    auto absolute = [](const QString &path) {
        const QFileInfo info(path);
        const QString canonical = info.canonicalFilePath();
        return canonical.isEmpty() ? QDir::cleanPath(info.absoluteFilePath()) : canonical;
    };
    const bool overridden = !overrideDataDir.isEmpty();
    const QString root = absolute(overridden ? overrideDataDir
        : QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation));
    const QString config = overridden ? root : absolute(
        QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation));
    const QString cache = overridden ? root + QStringLiteral("/cache") : absolute(
        QStandardPaths::writableLocation(QStandardPaths::CacheLocation));
    return {root, config + QStringLiteral("/config.json"), config + QStringLiteral("/credentials.json"),
            cache, root + QStringLiteral("/logs/aiomon.log"), root + QStringLiteral("/instance.lock")};
}

bool ensureDataDirectories(const AppPaths &paths, QString *error)
{
    if (!QDir().mkpath(paths.dataDir) || !QDir().mkpath(paths.cacheDir)
        || !QDir().mkpath(QFileInfo(paths.configFile).absolutePath())
        || !QDir().mkpath(QFileInfo(paths.logFile).absolutePath())) {
        if (error)
            *error = QStringLiteral("无法创建数据目录：%1").arg(paths.dataDir);
        return false;
    }
    return true;
}

} // namespace aiomon::services

