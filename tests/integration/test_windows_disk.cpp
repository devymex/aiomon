#include "platform/platform_factory.h"

#include <QDir>
#include <QtTest>

#define NOMINMAX
#include <windows.h>

class WindowsDiskTest final : public QObject {
    Q_OBJECT

private slots:
    void capacitySurvivesDriveSwitchAndMissingCounters()
    {
        const auto collector = aiomon::platform::createSystemCollector();
        const DWORD drives = GetLogicalDrives();
        QStringList readable;
        for (int i = 0; i < 26; ++i) {
            if (!(drives & (DWORD(1) << i))) continue;
            const QString root = QString(QChar('A' + i)) + QStringLiteral(":/");
            const QString native = QDir::toNativeSeparators(root);
            const UINT type = GetDriveTypeW(reinterpret_cast<LPCWSTR>(native.utf16()));
            if (type != DRIVE_FIXED && type != DRIVE_RAMDISK) continue;
            ULARGE_INTEGER free{}, total{};
            if (!GetDiskFreeSpaceExW(reinterpret_cast<LPCWSTR>(native.utf16()), &free, &total, nullptr)
                || total.QuadPart == 0) continue;

            // Exercise the real collector with both separator forms, including
            // non-system drives absent from Qt's mounted-volume list.
            for (const auto &target : {native, root}) {
                collector->setDiskTarget(target);
                const auto sample = collector->sample();
                QVERIFY2(sample.disk.status.valid, qPrintable(sample.disk.status.error));
                QCOMPARE(sample.disk.target, root);
                QVERIFY(sample.diskTargets.contains(root, Qt::CaseInsensitive));
                QCOMPARE(sample.disk.totalBytes, total.QuadPart);
                QVERIFY(sample.disk.usedBytes <= sample.disk.totalBytes);
                // Missing rate counters must preserve capacity validity.
                if (!sample.disk.throughputStatus.valid)
                    QVERIFY(!sample.disk.throughputStatus.error.isEmpty());
            }
            readable.append(root);
        }
        QVERIFY2(!readable.isEmpty(), "No readable fixed drive to test");
        for (auto it = readable.crbegin(); it != readable.crend(); ++it) {
            collector->setDiskTarget(*it);
            const auto sample = collector->sample();
            QVERIFY2(sample.disk.status.valid, qPrintable(sample.disk.status.error));
            QCOMPARE(sample.disk.target, *it);
        }
    }
};

QTEST_GUILESS_MAIN(WindowsDiskTest)
#include "test_windows_disk.moc"
