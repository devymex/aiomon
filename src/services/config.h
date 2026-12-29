#pragma once

#include <QJsonObject>
#include <QString>

namespace aiomon::services {

struct AppConfig {
    int schemaVersion = 1;
    double scale = 1.0;
    bool alwaysOnTop = false;
    QString cityName = QStringLiteral("北京"); // Legacy field; GUI display names come from GeoAPI, not this value.
    double latitude = 39.92;
    double longitude = 116.41;
    QString timeZone = QStringLiteral("Asia/Shanghai");
    QString qWeatherHost;
    QString monitorDrive;
    QString networkInterface;
    double backgroundOpacity = 242.0 / 255.0;
    bool restoreWindowPosition = false;
    int windowX = 0;
    int windowY = 0;
};

AppConfig defaultConfig();
QString validateConfig(const AppConfig &config);
AppConfig readConfig(const QString &path, QString *error = nullptr);
bool writeConfig(const QString &path, const AppConfig &config, QString *error = nullptr);
QJsonObject toJson(const AppConfig &config);

} // namespace aiomon::services

