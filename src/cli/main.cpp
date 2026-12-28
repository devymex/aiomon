#include "core/format.h"
#include "platform/platform_factory.h"
#include "services/app_paths.h"
#include "services/config.h"
#include "services/data_service.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcessEnvironment>
#include <QSysInfo>
#include <QTextStream>
#include <QThread>
#include <QTimer>
#include <QFileInfo>

using namespace aiomon;

namespace {

void printJson(const QJsonObject &object)
{
    QTextStream(stdout) << QJsonDocument(object).toJson(QJsonDocument::Compact) << Qt::endl;
}

QJsonObject statusObject(const platform::MetricStatus &status)
{
    return {{QStringLiteral("valid"), status.valid}, {QStringLiteral("error"), status.error}};
}

QJsonObject snapshotObject(const platform::SystemSnapshot &snapshot)
{
    return {
        {QStringLiteral("sampledAt"), snapshot.sampledAt.toString(Qt::ISODateWithMs)},
        {QStringLiteral("elapsedMs"), snapshot.elapsedMs},
        {QStringLiteral("cpu"), QJsonObject{{QStringLiteral("status"), statusObject(snapshot.cpu.status)},
            {QStringLiteral("usagePercent"), snapshot.cpu.status.valid ? QJsonValue(snapshot.cpu.usagePercent) : QJsonValue()}}},
        {QStringLiteral("memory"), QJsonObject{{QStringLiteral("status"), statusObject(snapshot.memory.status)},
            {QStringLiteral("usedBytes"), snapshot.memory.status.valid ? QJsonValue(static_cast<qint64>(snapshot.memory.usedBytes)) : QJsonValue()},
            {QStringLiteral("totalBytes"), snapshot.memory.status.valid ? QJsonValue(static_cast<qint64>(snapshot.memory.totalBytes)) : QJsonValue()}}},
        {QStringLiteral("disk"), QJsonObject{{QStringLiteral("status"), statusObject(snapshot.disk.status)},
            {QStringLiteral("target"), snapshot.disk.target},
            {QStringLiteral("usedBytes"), snapshot.disk.status.valid ? QJsonValue(static_cast<qint64>(snapshot.disk.usedBytes)) : QJsonValue()},
            {QStringLiteral("totalBytes"), snapshot.disk.status.valid ? QJsonValue(static_cast<qint64>(snapshot.disk.totalBytes)) : QJsonValue()},
            {QStringLiteral("readBytesPerSecond"), snapshot.disk.throughputStatus.valid ? QJsonValue(static_cast<qint64>(snapshot.disk.readBytesPerSecond)) : QJsonValue()},
            {QStringLiteral("writeBytesPerSecond"), snapshot.disk.throughputStatus.valid ? QJsonValue(static_cast<qint64>(snapshot.disk.writeBytesPerSecond)) : QJsonValue()},
            {QStringLiteral("throughputStatus"), statusObject(snapshot.disk.throughputStatus)}}},
        {QStringLiteral("network"), QJsonObject{{QStringLiteral("status"), statusObject(snapshot.network.status)},
            {QStringLiteral("interface"), snapshot.network.interfaceName},
            {QStringLiteral("address"), snapshot.network.address},
            {QStringLiteral("receiveBytesPerSecond"), snapshot.network.status.valid ? QJsonValue(static_cast<qint64>(snapshot.network.receiveBytesPerSecond)) : QJsonValue()},
            {QStringLiteral("transmitBytesPerSecond"), snapshot.network.status.valid ? QJsonValue(static_cast<qint64>(snapshot.network.transmitBytesPerSecond)) : QJsonValue()}}},
        {QStringLiteral("diskTargets"), QJsonArray::fromStringList(snapshot.diskTargets)},
        {QStringLiteral("networkInterfaces"), QJsonArray::fromStringList(snapshot.networkInterfaces)}
    };
}

} // namespace

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("Aiomon"));
    app.setApplicationName(QStringLiteral("Aiomon"));
    app.setApplicationVersion(QStringLiteral("0.1.0"));
    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Aiomon 无界面诊断工具"));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(QStringLiteral("command"), QStringLiteral("info、sample、paths、check-config 或 sync（联网）"));
    QCommandLineOption jsonOption(QStringLiteral("json"), QStringLiteral("输出 JSON"));
    QCommandLineOption countOption(QStringLiteral("count"), QStringLiteral("采样次数"), QStringLiteral("count"), QStringLiteral("1"));
    QCommandLineOption intervalOption(QStringLiteral("interval-ms"), QStringLiteral("采样间隔（毫秒）"), QStringLiteral("ms"), QStringLiteral("1000"));
    QCommandLineOption dataDirOption(QStringLiteral("data-dir"), QStringLiteral("覆盖数据目录"), QStringLiteral("path"));
    parser.addOption(jsonOption);
    parser.addOption(countOption);
    parser.addOption(intervalOption);
    parser.addOption(dataDirOption);
    parser.process(app);
    const QString command = parser.positionalArguments().value(0);
    if (parser.positionalArguments().size() != 1) {
        printJson({{QStringLiteral("schemaVersion"), 1}, {QStringLiteral("error"), QStringLiteral("需要且仅允许一个命令；使用 --help 查看用法")}});
        return 2;
    }
    const services::AppPaths paths = services::makeAppPaths(parser.value(dataDirOption));

    if (command == QStringLiteral("paths")) {
        printJson({{QStringLiteral("schemaVersion"), 1}, {QStringLiteral("dataDir"), paths.dataDir}, {QStringLiteral("configFile"), paths.configFile},
                   {QStringLiteral("credentialsFile"), paths.credentialsFile}, {QStringLiteral("cacheDir"), paths.cacheDir},
                   {QStringLiteral("logFile"), paths.logFile}, {QStringLiteral("lockFile"), paths.lockFile}});
        return 0;
    }
    if (command == QStringLiteral("info")) {
        printJson({{QStringLiteral("schemaVersion"), 1}, {QStringLiteral("version"), QStringLiteral("0.1.0")},
                   {QStringLiteral("platform"), QSysInfo::prettyProductName()},
                   {QStringLiteral("qtVersion"), QString::fromLatin1(qVersion())},
                   {QStringLiteral("capabilities"), QJsonObject{{QStringLiteral("cpu"), true}, {QStringLiteral("memory"), true},
                        {QStringLiteral("diskCapacity"), true}, {QStringLiteral("diskThroughput"), true}, {QStringLiteral("network"), true}}},
                   {QStringLiteral("architecture"), QSysInfo::currentCpuArchitecture()},
                   {QStringLiteral("wsl"), QProcessEnvironment::systemEnvironment().contains(QStringLiteral("WSL_INTEROP"))}});
        return 0;
    }
    if (command == QStringLiteral("check-config")) {
        QString error;
        const services::AppConfig config = services::readConfig(paths.configFile, &error);
        printJson({{QStringLiteral("schemaVersion"), 1}, {QStringLiteral("valid"), error.isEmpty()}, {QStringLiteral("error"), error},
                   {QStringLiteral("configSchemaVersion"), config.schemaVersion}, {QStringLiteral("cityName"), config.cityName},
                   {QStringLiteral("scale"), config.scale}});
        return error.isEmpty() ? 0 : 3;
    }
    if (command == QStringLiteral("sync")) {
        if (QFileInfo::exists(paths.dataDir + QStringLiteral("/.demo-only"))) {
            printJson({{QStringLiteral("schemaVersion"), 1}, {QStringLiteral("error"), QStringLiteral("演示数据目录禁止真实联网同步")}}); return 3;
        }
        QString error;
        const auto config = services::readConfig(paths.configFile, &error);
        if (error.isEmpty()) services::ensureDataDirectories(paths, &error);
        const auto credential = error.isEmpty() ? services::readCredentials(paths.credentialsFile, &error) : services::Credentials();
        if (!error.isEmpty()) { printJson({{QStringLiteral("schemaVersion"), 1}, {QStringLiteral("error"), error}}); return 3; }
        services::QtHttpClient http;
        services::DataService data(paths, &http);
        data.configure(config, credential);
        QObject::connect(&data, &services::DataService::settled, &app, &QCoreApplication::quit);
        QTimer::singleShot(0, &app, [&] { data.refresh(QDate::currentDate().year()); });
        app.exec();
        bool failed = false;
        const auto diagnostics = data.diagnostics();
        for (const auto &state : diagnostics) if (!state.toObject().value(QStringLiteral("error")).toString().isEmpty()) failed = true;
        printJson({{QStringLiteral("schemaVersion"), 1}, {QStringLiteral("weatherStatus"), data.status()},
            {QStringLiteral("states"), diagnostics}, {QStringLiteral("partial"), failed}});
        return failed ? 1 : 0;
    }
    if (command == QStringLiteral("sample")) {
        bool ok = false;
        const int count = parser.value(countOption).toInt(&ok);
        if (!ok || count < 1 || count > 120) {
            printJson({{QStringLiteral("schemaVersion"), 1}, {QStringLiteral("error"), QStringLiteral("count 必须为 1–120")}});
            return 2;
        }
        const int interval = parser.value(intervalOption).toInt(&ok);
        if (!ok || interval < 1 || interval > 60000) {
            printJson({{QStringLiteral("schemaVersion"), 1}, {QStringLiteral("error"), QStringLiteral("interval-ms 必须为 1–60000")}});
            return 2;
        }
        const auto collector = platform::createSystemCollector();
        QString configError;
        const auto config = services::readConfig(paths.configFile, &configError);
        if (!configError.isEmpty()) { printJson({{QStringLiteral("schemaVersion"), 1}, {QStringLiteral("error"), configError}}); return 3; }
        collector->setDiskTarget(config.monitorDrive);
        collector->setNetworkInterface(config.networkInterface);
        QJsonArray samples;
        bool partial = true;
        for (int i = 0; i < count; ++i) {
            const auto snapshot = collector->sample();
            samples.append(snapshotObject(snapshot));
            partial = !snapshot.cpu.status.valid || !snapshot.memory.status.valid || !snapshot.disk.status.valid
                || !snapshot.disk.throughputStatus.valid || !snapshot.network.status.valid;
            if (i + 1 < count && interval > 0)
                QThread::msleep(static_cast<unsigned long>(interval));
        }
        printJson({{QStringLiteral("schemaVersion"), 1}, {QStringLiteral("partial"), partial}, {QStringLiteral("samples"), samples}});
        return partial ? 1 : 0; // Final sample decides; warm-up samples retain nulls.
    }
    printJson({{QStringLiteral("schemaVersion"), 1}, {QStringLiteral("error"), QStringLiteral("未知或未实现的命令；使用 --help 查看用法")}});
    return 2;
}

