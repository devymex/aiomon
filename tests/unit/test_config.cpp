#include "services/app_paths.h"
#include "services/config.h"

#include <QFile>
#include <QJsonDocument>
#include <QLockFile>
#include <QTemporaryDir>
#include <QtTest>

using namespace aiomon::services;

class ConfigTest final : public QObject {
    Q_OBJECT

private slots:
    void rejectsMalformedFiles_data()
    {
        QTest::addColumn<QByteArray>("data");
        QTest::newRow("broken-json") << QByteArray("{");
        QTest::newRow("array") << QByteArray("[]");
        QTest::newRow("unversioned") << QByteArray("{}");
        QTest::newRow("future-version") << QByteArray("{\"schemaVersion\":999}");
        QTest::newRow("fractional-version") << QByteArray("{\"schemaVersion\":1.5}");
        QTest::newRow("scale-type") << QByteArray("{\"schemaVersion\":1,\"scale\":\"1.25\"}");
        QTest::newRow("scale-range") << QByteArray("{\"schemaVersion\":1,\"scale\":0}");
        QTest::newRow("null-city") << QByteArray("{\"schemaVersion\":1,\"cityName\":null}");
        QTest::newRow("top-type") << QByteArray("{\"schemaVersion\":1,\"alwaysOnTop\":1}");
        QTest::newRow("bad-latitude") << QByteArray("{\"schemaVersion\":1,\"latitude\":91}");
        QTest::newRow("foreign-host") << QByteArray("{\"schemaVersion\":1,\"qWeatherHost\":\"weather.invalid\"}");
        QTest::newRow("host-url") << QByteArray("{\"schemaVersion\":1,\"qWeatherHost\":\"https://example.qweatherapi.com/\"}");
        QTest::newRow("oversize") << QByteArray(65537, ' ');
    }

    void rejectsMalformedFiles()
    {
        QFETCH(QByteArray, data);
        QVERIFY(QDir().mkpath(QStringLiteral(".local/tests")));
        QTemporaryDir temp(QStringLiteral(".local/tests/config-invalid-XXXXXX"));
        QVERIFY(temp.isValid());
        const QString path = temp.filePath(QStringLiteral("config.json"));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(data), qint64(data.size()));
        file.close();
        QString error;
        readConfig(path, &error);
        QVERIFY(!error.isEmpty());
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), data);
    }

    void failedWritesKeepPreviousConfig()
    {
        QVERIFY(QDir().mkpath(QStringLiteral(".local/tests")));
        QTemporaryDir temp(QStringLiteral(".local/tests/config-lock-XXXXXX"));
        QVERIFY(temp.isValid());
        const QString path = temp.filePath(QStringLiteral("config.json"));
        QString error;
        QVERIFY(writeConfig(path, defaultConfig(), &error));
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QByteArray original = file.readAll();
        file.close();
        AppConfig changed = defaultConfig();
        changed.scale = 1.5;
        {
            QLockFile competingWriter(path + QStringLiteral(".lock"));
            QVERIFY(competingWriter.tryLock(0));
            QVERIFY(!writeConfig(path, changed, &error));
            QVERIFY(!error.isEmpty());
        }
        changed.scale = -1;
        QVERIFY(!writeConfig(path, changed, &error));
        QVERIFY(!error.isEmpty());
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), original);
        file.close();
        changed.scale = 1.5;
        QVERIFY(writeConfig(path, changed, &error));
        QVERIFY(error.isEmpty());
        QCOMPARE(readConfig(path, &error).scale, 1.5);
        QVERIFY(error.isEmpty());
    }

    void validate()
    {
        AppConfig config;
        QVERIFY(validateConfig(config).isEmpty());
        config.latitude = 90.01;
        QVERIFY(!validateConfig(config).isEmpty());
        config = defaultConfig();
        config.qWeatherHost = QStringLiteral("example.qweatherapi.com");
        QVERIFY(validateConfig(config).isEmpty());
        config.qWeatherHost = QStringLiteral("example.qweatherapi.com.evil.test");
        QVERIFY(!validateConfig(config).isEmpty());
        config = defaultConfig();
        config.timeZone = QStringLiteral("Not/A_Timezone");
        QVERIFY(!validateConfig(config).isEmpty());
    }

    void roundTripAndIsolation()
    {
        QVERIFY(QDir().mkpath(QStringLiteral(".local/tests")));
        QTemporaryDir temp(QStringLiteral(".local/tests/config-XXXXXX"));
        QVERIFY(temp.isValid());
        const auto paths = makeAppPaths(temp.path() + QStringLiteral("/中文 空格"));
        QString error;
        QVERIFY2(ensureDataDirectories(paths, &error), qPrintable(error));
        for (const auto &path : {paths.configFile, paths.credentialsFile, paths.cacheDir, paths.logFile, paths.lockFile})
            QVERIFY(path.startsWith(paths.dataDir + QLatin1Char('/')));
        AppConfig config;
        config.scale = 1.25;
        config.cityName = QStringLiteral("测试城市");
        QVERIFY2(writeConfig(paths.configFile, config, &error), qPrintable(error));
        const auto loaded = readConfig(paths.configFile, &error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(loaded.cityName, config.cityName);
        QCOMPARE(loaded.scale, config.scale);
        QVERIFY(!QFile::exists(paths.credentialsFile));

        QFile file(paths.configFile);
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        file.write("{\"schemaVersion\":999}");
        file.close();
        readConfig(paths.configFile, &error);
        QVERIFY(!error.isEmpty());
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), QByteArray("{\"schemaVersion\":999}"));
    }
};

QTEST_GUILESS_MAIN(ConfigTest)
#include "test_config.moc"
