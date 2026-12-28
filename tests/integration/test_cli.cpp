#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTemporaryDir>
#include <QtTest>

class CliTest final : public QObject {
    Q_OBJECT

    struct Result {
        int exitCode = -1;
        QJsonObject json;
        QByteArray error;
    };

    Result run(const QStringList &arguments)
    {
        QProcess process;
        QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
        environment.remove(QStringLiteral("DISPLAY"));
        environment.remove(QStringLiteral("WAYLAND_DISPLAY"));
        environment.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("invalid-no-gui-plugin"));
        process.setProcessEnvironment(environment);
        process.start(QString::fromUtf8(AIOMON_CLI_PATH), arguments);
        if (!process.waitForFinished(10000)) {
            process.kill();
            process.waitForFinished();
            return {-1, {}, process.errorString().toUtf8()};
        }
        return {process.exitCode(), QJsonDocument::fromJson(process.readAllStandardOutput()).object(),
                process.readAllStandardError()};
    }

private slots:
    void infoWithoutGui()
    {
        const Result result = run({QStringLiteral("info"), QStringLiteral("--json")});
        QCOMPARE(result.exitCode, 0);
        QCOMPARE(result.json.value(QStringLiteral("schemaVersion")).toInt(), 1);
        QVERIFY(result.json.value(QStringLiteral("capabilities")).isObject());
        QVERIFY(!result.json.value(QStringLiteral("qtVersion")).toString().isEmpty());
    }

    void pathsAndMissingConfigDoNotWrite()
    {
        QVERIFY(QDir().mkpath(QStringLiteral(".local/tests")));
        QTemporaryDir temp(QStringLiteral(".local/tests/cli-XXXXXX"));
        QVERIFY(temp.isValid());
        const QString root = QDir(temp.path()).absoluteFilePath(QStringLiteral("中文 空格/isolated"));
        Result result = run({QStringLiteral("paths"), QStringLiteral("--data-dir"), root, QStringLiteral("--json")});
        QCOMPARE(result.exitCode, 0);
        QCOMPARE(result.json.value(QStringLiteral("dataDir")).toString(), QDir::cleanPath(root));
        for (const QString &field : {QStringLiteral("configFile"), QStringLiteral("credentialsFile"),
                 QStringLiteral("cacheDir"), QStringLiteral("logFile"), QStringLiteral("lockFile")})
            QVERIFY(result.json.value(field).toString().startsWith(QDir::cleanPath(root) + QLatin1Char('/')));
        result = run({QStringLiteral("check-config"), QStringLiteral("--data-dir"), root, QStringLiteral("--json")});
        QCOMPARE(result.exitCode, 0);
        QVERIFY(result.json.value(QStringLiteral("valid")).toBool());
        QVERIFY(!QDir(root).exists());
    }

    void malformedConfigIsNotOverwritten()
    {
        QVERIFY(QDir().mkpath(QStringLiteral(".local/tests")));
        QTemporaryDir temp(QStringLiteral(".local/tests/cli-invalid-XXXXXX"));
        QVERIFY(temp.isValid());
        QFile file(temp.filePath(QStringLiteral("config.json")));
        QVERIFY(file.open(QIODevice::WriteOnly));
        const QByteArray data("{\"schemaVersion\":999}");
        QCOMPARE(file.write(data), qint64(data.size()));
        file.close();
        const Result result = run({QStringLiteral("check-config"), QStringLiteral("--data-dir"), temp.path(), QStringLiteral("--json")});
        QCOMPARE(result.exitCode, 3);
        QVERIFY(!result.json.value(QStringLiteral("valid")).toBool(true));
        QVERIFY(!result.json.value(QStringLiteral("error")).toString().isEmpty());
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), data);
    }

    void finiteSamples()
    {
        const Result result = run({QStringLiteral("sample"), QStringLiteral("--count"), QStringLiteral("2"),
            QStringLiteral("--interval-ms"), QStringLiteral("100"), QStringLiteral("--json")});
        QVERIFY(result.exitCode == 0 || result.exitCode == 1);
        QCOMPARE(result.exitCode, result.json.value(QStringLiteral("partial")).toBool() ? 1 : 0);
        const QJsonArray samples = result.json.value(QStringLiteral("samples")).toArray();
        QCOMPARE(samples.size(), 2);
        const auto firstCpu = samples[0].toObject().value(QStringLiteral("cpu")).toObject();
        QVERIFY(!firstCpu.value(QStringLiteral("status")).toObject().value(QStringLiteral("valid")).toBool());
        QVERIFY(firstCpu.value(QStringLiteral("usagePercent")).isNull());
        QVERIFY(samples[1].toObject().value(QStringLiteral("elapsedMs")).toInteger() > 0);
    }
    void demoDirectoryCannotSync()
    {
        QTemporaryDir dir; QVERIFY(dir.isValid());
        QFile marker(dir.filePath(QStringLiteral(".demo-only"))); QVERIFY(marker.open(QIODevice::WriteOnly)); marker.close();
        const auto result = run({QStringLiteral("sync"), QStringLiteral("--data-dir"), dir.path(), QStringLiteral("--json")});
        QCOMPARE(result.exitCode, 3); QVERIFY(!result.json.value(QStringLiteral("error")).toString().isEmpty());
        QVERIFY(!QDir(dir.filePath(QStringLiteral("cache"))).exists());
    }

    void invalidArguments()
    {
        QCOMPARE(run({QStringLiteral("sample"), QStringLiteral("--count"), QStringLiteral("0")}).exitCode, 2);
        QCOMPARE(run({QStringLiteral("sample"), QStringLiteral("--interval-ms"), QStringLiteral("-1")}).exitCode, 2);
        QCOMPARE(run({QStringLiteral("not-a-command")}).exitCode, 2);
    }
};

QTEST_GUILESS_MAIN(CliTest)
#include "test_cli.moc"
