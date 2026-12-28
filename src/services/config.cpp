#include "services/config.h"

#include <QFile>
#include <QJsonDocument>
#include <QSaveFile>
#include <QRegularExpression>
#include <QTimeZone>
#include <QLockFile>
#include <QStringList>
#include <cmath>

namespace aiomon::services {

AppConfig defaultConfig()
{
    return {};
}

QString validateConfig(const AppConfig &config)
{
    if (config.schemaVersion != 1)
        return QStringLiteral("不支持的配置版本");
    if (!std::isfinite(config.scale) || config.scale < 0.75 || config.scale > 2.0)
        return QStringLiteral("缩放必须在 0.75–2.0 之间");
    if (!std::isfinite(config.backgroundOpacity) || config.backgroundOpacity < 0 || config.backgroundOpacity > 1)
        return QStringLiteral("背景透明度必须在 0–1 之间");
    if (config.monitorDrive.size() > 1024 || config.networkInterface.size() > 256)
        return QStringLiteral("监控目标过长");
    if (qAbs(qint64(config.windowX)) > 100000 || qAbs(qint64(config.windowY)) > 100000)
        return QStringLiteral("窗口位置超出有效范围");
    if (!std::isfinite(config.latitude) || config.latitude < -90 || config.latitude > 90)
        return QStringLiteral("纬度必须在 -90–90 之间");
    if (!std::isfinite(config.longitude) || config.longitude < -180 || config.longitude > 180)
        return QStringLiteral("经度必须在 -180–180 之间");
    if (config.cityName.trimmed().isEmpty() || config.cityName.size() > 128)
        return QStringLiteral("城市显示名不能为空且不能超过 128 个字符");
    if (config.timeZone.isEmpty() || !QTimeZone::isTimeZoneIdAvailable(config.timeZone.toUtf8()))
        return QStringLiteral("无效的 IANA 时区");
    // Config stores a host only, without scheme, port, path or credentials.
    static const QRegularExpression host(QStringLiteral(
        "^(?:[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?\\.)+qweatherapi\\.com$"));
    if (!config.qWeatherHost.isEmpty()
        && (config.qWeatherHost.size() > 253 || !host.match(config.qWeatherHost).hasMatch()))
        return QStringLiteral("服务 Host 必须是和风 HTTPS 服务的域名，不带协议或路径");
    return {};
}

QJsonObject toJson(const AppConfig &config)
{
    return {
        {QStringLiteral("schemaVersion"), config.schemaVersion},
        {QStringLiteral("scale"), config.scale},
        {QStringLiteral("alwaysOnTop"), config.alwaysOnTop},
        {QStringLiteral("cityName"), config.cityName},
        {QStringLiteral("latitude"), config.latitude},
        {QStringLiteral("longitude"), config.longitude},
        {QStringLiteral("timeZone"), config.timeZone},
        {QStringLiteral("qWeatherHost"), config.qWeatherHost},
        {QStringLiteral("monitorDrive"), config.monitorDrive},
        {QStringLiteral("networkInterface"), config.networkInterface},
        {QStringLiteral("backgroundOpacity"), config.backgroundOpacity},
        {QStringLiteral("restoreWindowPosition"), config.restoreWindowPosition},
        {QStringLiteral("windowX"), config.windowX}, {QStringLiteral("windowY"), config.windowY}
    };
}

AppConfig readConfig(const QString &path, QString *error)
{
    if (error)
        error->clear();
    AppConfig config = defaultConfig();
    QFile file(path);
    if (!file.exists())
        return config;
    if (!file.open(QIODevice::ReadOnly)) {
        if (error)
            *error = file.errorString();
        return config;
    }
    if (file.size() > 65536) {
        if (error)
            *error = QStringLiteral("配置文件超过 64 KiB 上限");
        return config;
    }
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        if (error)
            *error = QStringLiteral("配置 JSON 无效：%1").arg(parseError.errorString());
        return config;
    }
    const QJsonObject object = document.object();
    if (!object.value(QStringLiteral("schemaVersion")).isDouble()
        || object.value(QStringLiteral("schemaVersion")).toDouble() != 1.0) {
        if (error)
            *error = QStringLiteral("不支持的配置版本");
        return config;
    }
    const QStringList numbers{QStringLiteral("scale"), QStringLiteral("latitude"), QStringLiteral("longitude"), QStringLiteral("backgroundOpacity")};
    const QStringList strings{QStringLiteral("cityName"), QStringLiteral("timeZone"), QStringLiteral("qWeatherHost"), QStringLiteral("monitorDrive"), QStringLiteral("networkInterface")};
    for (const QString &key : numbers) {
        if (object.contains(key) && !object.value(key).isDouble()) {
            if (error)
                *error = QStringLiteral("配置数值字段类型无效：%1").arg(key);
            return config;
        }
    }
    for (const QString &key : strings) {
        if (object.contains(key) && !object.value(key).isString()) {
            if (error)
                *error = QStringLiteral("配置文本字段类型无效：%1").arg(key);
            return config;
        }
    }
    if (object.contains(QStringLiteral("alwaysOnTop")) && !object.value(QStringLiteral("alwaysOnTop")).isBool()) {
        if (error)
            *error = QStringLiteral("alwaysOnTop 必须是布尔值");
        return config;
    }
    for (const auto &key : {QStringLiteral("windowX"), QStringLiteral("windowY")}) {
        const auto v = object.value(key);
        if (!v.isUndefined() && (!v.isDouble() || !std::isfinite(v.toDouble()) || v.toDouble() != std::floor(v.toDouble()) || qAbs(v.toDouble()) > 100000)) {
            if (error) *error = QStringLiteral("窗口位置必须为有效整数");
            return config;
        }
    }
    if (object.contains(QStringLiteral("restoreWindowPosition")) && !object.value(QStringLiteral("restoreWindowPosition")).isBool()) {
        if (error) *error = QStringLiteral("restoreWindowPosition 必须为布尔值");
        return config;
    }
    config.schemaVersion = 1;
    config.scale = object.value(QStringLiteral("scale")).toDouble(1.0);
    config.alwaysOnTop = object.value(QStringLiteral("alwaysOnTop")).toBool(false);
    config.cityName = object.value(QStringLiteral("cityName")).toString(config.cityName);
    config.latitude = object.value(QStringLiteral("latitude")).toDouble(config.latitude);
    config.longitude = object.value(QStringLiteral("longitude")).toDouble(config.longitude);
    config.timeZone = object.value(QStringLiteral("timeZone")).toString(config.timeZone);
    config.qWeatherHost = object.value(QStringLiteral("qWeatherHost")).toString();
    config.monitorDrive = object.value(QStringLiteral("monitorDrive")).toString();
    config.networkInterface = object.value(QStringLiteral("networkInterface")).toString();
    config.backgroundOpacity = object.value(QStringLiteral("backgroundOpacity")).toDouble(config.backgroundOpacity);
    config.restoreWindowPosition = object.value(QStringLiteral("restoreWindowPosition")).toBool();
    config.windowX = object.value(QStringLiteral("windowX")).toInt();
    config.windowY = object.value(QStringLiteral("windowY")).toInt();
    const QString validationError = validateConfig(config);
    if (!validationError.isEmpty()) {
        if (error)
            *error = validationError;
        return defaultConfig();
    }
    return config;
}

bool writeConfig(const QString &path, const AppConfig &config, QString *error)
{
    if (error)
        error->clear();
    const QString validationError = validateConfig(config);
    if (!validationError.isEmpty()) {
        if (error)
            *error = validationError;
        return false;
    }
    // All configuration writers must take this same lock.
    QLockFile lock(path + QStringLiteral(".lock"));
    if (!lock.tryLock(0)) {
        if (error)
            *error = QStringLiteral("配置被另一个写入者占用");
        return false;
    }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error)
            *error = file.errorString();
        return false;
    }
    const QByteArray data = QJsonDocument(toJson(config)).toJson(QJsonDocument::Indented);
    if (file.write(data) != data.size()) {
        if (error)
            *error = file.errorString();
        return false;
    }
    if (!file.commit()) {
        if (error)
            *error = file.errorString();
        return false;
    }
    return true;
}

} // namespace aiomon::services

