#pragma once

#include <QDir>
#include <QString>

namespace aiomon::services {

struct AppPaths {
    QString dataDir;
    QString configFile;
    QString credentialsFile;
    QString cacheDir;
    QString logFile;
    QString lockFile;
};

AppPaths makeAppPaths(const QString &overrideDataDir = {});
bool ensureDataDirectories(const AppPaths &paths, QString *error = nullptr);

} // namespace aiomon::services

