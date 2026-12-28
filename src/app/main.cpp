#include "app/dashboard_controller.h"
#include "services/app_paths.h"
#include "services/config.h"
#include "services/diagnostic_log.h"
#include "app/demo_data.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QCryptographicHash>
#include <QIcon>
#include <QFileInfo>
#include <QDir>
#include <QEvent>
#include <QLocalServer>
#include <QLocalSocket>
#include <QLockFile>
#include <QMenu>
#include <QMessageBox>
#include <QOperatingSystemVersion>
#include <QPainter>
#include <QPixmap>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QSystemTrayIcon>
#include <QTimer>
#include <QScreen>
#include <algorithm>

using namespace aiomon;

namespace {

class EdgeSnapFilter final : public QObject {
public:
    explicit EdgeSnapFilter(QQuickWindow *window, QObject *parent = nullptr)
        : QObject(parent), window_(window) {}

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (watched != window_ || event->type() != QEvent::Move || snapping_ || !window_->isVisible())
            return QObject::eventFilter(watched, event);

        QScreen *screen = window_->screen();
        if (!screen) return QObject::eventFilter(watched, event);

        const QRect area = screen->availableGeometry();
        const QRect geometry = window_->geometry();
        constexpr int threshold = 16;
        // Align the actual QML content rectangle. A frameless Windows window
        // can have a one-pixel native offset between its frame and content;
        // aligning the frame leaves a visible one-pixel gap.
        int x = window_->x();
        int y = window_->y();
        if (qAbs(geometry.left() - area.left()) <= threshold) x += area.left() - geometry.left();
        else if (qAbs(geometry.right() - area.right()) <= threshold) x += area.right() - geometry.right();
        if (qAbs(geometry.top() - area.top()) <= threshold) y += area.top() - geometry.top();
        else if (qAbs(geometry.bottom() - area.bottom()) <= threshold) y += area.bottom() - geometry.bottom();

        if (x != window_->x() || y != window_->y()) {
            snapping_ = true;
            window_->setPosition(x, y);
            snapping_ = false;
        }
        return QObject::eventFilter(watched, event);
    }

private:
    QQuickWindow *window_ = nullptr;
    bool snapping_ = false;
};

QIcon trayIcon()
{
    QPixmap image(64, 64);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(QColor(153, 222, 191), 4));
    painter.setBrush(QColor(23, 29, 36));
    painter.drawRoundedRect(QRectF(4, 4, 56, 56), 12, 12);
    painter.drawEllipse(QPointF(32, 32), 20, 20);
    painter.drawLine(32, 32, 32, 17);
    painter.drawLine(32, 32, 44, 39);
    return QIcon(image);
}

} // namespace

int main(int argc, char *argv[])
{
    QApplication application(argc, argv);
    application.setOrganizationName(QStringLiteral("Aiomon"));
    application.setApplicationName(QStringLiteral("Aiomon"));
    application.setApplicationVersion(QStringLiteral("0.1.0"));
    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addVersionOption();
    const QCommandLineOption dataDirOption(QStringLiteral("data-dir"), QStringLiteral("覆盖数据目录"), QStringLiteral("path"));
    parser.addOption(dataDirOption);
    const QCommandLineOption demoOption(QStringLiteral("demo"), QStringLiteral("无网络演示；必须指定全新 --data-dir，所有数据显示为演示"));
    parser.addOption(demoOption);
    parser.process(application);

    const auto paths = services::makeAppPaths(parser.value(dataDirOption));
    const bool demo = parser.isSet(demoOption);
    const auto demoMarker = paths.dataDir + QStringLiteral("/.demo-only");
    if (!demo && QFileInfo::exists(demoMarker)) {
        QMessageBox::critical(nullptr, QStringLiteral("Aiomon"), QStringLiteral("此目录仅供演示，禁止作为真实数据启动。请选择其他目录。"));
        return 2;
    }
    if (demo && (parser.value(dataDirOption).isEmpty() || (QDir(paths.dataDir).exists()
        && !QDir(paths.dataDir).entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System).isEmpty()))) {
        QMessageBox::critical(nullptr, QStringLiteral("Aiomon"), QStringLiteral("演示只允许使用显式指定的全新空数据目录，不读取正常配置或凭据。"));
        return 2;
    }
    QString error;
    if (!services::ensureDataDirectories(paths, &error)) {
        QMessageBox::critical(nullptr, QStringLiteral("Aiomon"), error);
        return 2;
    }
    if (demo) { QFile marker(demoMarker); if (!marker.open(QIODevice::WriteOnly | QIODevice::NewOnly)) return 2; }
    QString identity = QFileInfo(paths.dataDir).canonicalFilePath();
    if (QOperatingSystemVersion::currentType() == QOperatingSystemVersion::Windows)
        identity = identity.toCaseFolded();
    const QString serverName = QStringLiteral("aiomon-") + QString::fromLatin1(
        QCryptographicHash::hash(identity.toUtf8(), QCryptographicHash::Sha256).toHex());
    QLockFile lock(paths.lockFile);
    lock.setStaleLockTime(0);
    if (!lock.tryLock(0)) {
        QLocalSocket socket;
        socket.connectToServer(serverName);
        if (socket.waitForConnected(1500)) {
            socket.write("show\n");
            socket.flush();
            if ((socket.bytesAvailable() > 0 || socket.waitForReadyRead(1500)) && socket.readAll().startsWith("ok"))
                return 0;
        }
        QMessageBox::warning(nullptr, QStringLiteral("Aiomon"), QStringLiteral("已有实例占用此数据目录，但暂时无法唤回。请稍后重试。"));
        return 4;
    }

    auto config = services::readConfig(paths.configFile, &error);
    if (demo) {
        config.qWeatherHost = QStringLiteral("demo.re.qweatherapi.com");
        services::Credentials fake{QStringLiteral("fake-demo-key-not-a-credential"), QStringLiteral("demo")};
        if (!services::writeCredentials(paths.credentialsFile, fake, &error)) return 3;
    }
    if (!error.isEmpty()) {
        QMessageBox::critical(nullptr, QStringLiteral("Aiomon"), error);
        return 3; // Never overwrite a corrupt or newer configuration on exit.
    }
    const bool windows = QOperatingSystemVersion::currentType() == QOperatingSystemVersion::Windows;
    const bool trayAvailable = QSystemTrayIcon::isSystemTrayAvailable();
    if (windows && !trayAvailable) {
        QMessageBox::critical(nullptr, QStringLiteral("Aiomon"), QStringLiteral("系统托盘不可用，无法建立可恢复入口，应用将退出。"));
        return 5;
    }
    application.setQuitOnLastWindowClosed(false);
    services::appendDiagnostic(paths.logFile, services::LogEvent::Started);
    application.setWindowIcon(trayIcon());
    app::DemoHttp demoHttp;
    app::DashboardController controller(config.cityName, nullptr, demo ? app::SystemSampler::Factory([] { return std::make_unique<app::DemoCollector>(); }) : app::SystemSampler::Factory(), demo);
    controller.initialize(paths, config, demo ? &demoHttp : nullptr);

    QQmlApplicationEngine engine;
    engine.setInitialProperties({{QStringLiteral("dashboard"), QVariant::fromValue(&controller)},
                                 {QStringLiteral("desktopIsWindows"), windows}});
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    if (engine.rootObjects().isEmpty())
        return 3;
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
    if (!window)
        return 3;
    QQuickWindow *settingsWindow = nullptr;
    for (auto *candidate : QGuiApplication::topLevelWindows()) {
        if (candidate->objectName() == QStringLiteral("aiomon-settings")) {
            settingsWindow = qobject_cast<QQuickWindow *>(candidate);
            break;
        }
    }
    if (!settingsWindow)
        return 3;
    auto applyTopRequest = [window, &controller] {
        const bool wasVisible = window->isVisible();
        window->setFlag(Qt::WindowStaysOnTopHint, controller.alwaysOnTop());
        if (wasVisible)
            window->show(); // Do not request activation when changing this flag.
    };
    applyTopRequest();
    QObject::connect(&controller, &app::DashboardController::alwaysOnTopChanged, window, applyTopRequest);

    const auto placeSettings = [window, settingsWindow, &controller, windows] {
        settingsWindow->setFlag(Qt::WindowStaysOnTopHint, windows && controller.alwaysOnTop());
        if (windows) settingsWindow->setFlag(Qt::MSWindowsFixedSizeDialogHint, true);
        const QSize fixedSize = settingsWindow->size();
        settingsWindow->setMinimumSize(fixedSize);
        settingsWindow->setMaximumSize(fixedSize);
        if (!settingsWindow->isVisible()) return;

        // Always use the panel's screen.  The settings window may still report
        // the primary screen while it is being shown at its old/default
        // position, which was the source of off-screen title bars.
        QScreen *screen = window->screen();
        if (!screen) screen = QGuiApplication::primaryScreen();
        if (!screen) return;
        const QRect area = screen->availableGeometry();
        const QRect frame = settingsWindow->frameGeometry();
        if (frame.isEmpty()) return;
        const int centeredFrameX = window->x() + (window->width() - frame.width()) / 2;
        const int centeredFrameY = window->y() + (window->height() - frame.height()) / 2;
        const int maxFrameX = qMax(area.left(), area.right() - frame.width() + 1);
        const int maxFrameY = qMax(area.top(), area.bottom() - frame.height() + 1);
        const int targetFrameX = std::clamp(centeredFrameX, area.left(), maxFrameX);
        const int targetFrameY = std::clamp(centeredFrameY, area.top(), maxFrameY);
        // Move by the frame delta rather than assigning a content coordinate;
        // this accounts for the native title-bar offset on Windows.
        settingsWindow->setPosition(settingsWindow->x() + targetFrameX - frame.x(),
            settingsWindow->y() + targetFrameY - frame.y());
    };
    const auto scheduleSettingsPlacement = [placeSettings] {
        QTimer::singleShot(0, placeSettings);
        // The native frame metrics can be finalized one event turn after
        // visibleChanged on Windows.
        QTimer::singleShot(50, placeSettings);
    };
    QObject::connect(settingsWindow, &QWindow::visibleChanged, settingsWindow, [scheduleSettingsPlacement] {
        scheduleSettingsPlacement();
    });
    QObject::connect(&controller, &app::DashboardController::alwaysOnTopChanged, settingsWindow, [placeSettings] {
        placeSettings();
    });

    const auto fitOnScreen = [window, windows] {
        if (!windows) return; // Wayland owns global placement.
        QRect area;
        for (auto *screen : QGuiApplication::screens()) {
            if (screen->availableGeometry().intersects(window->geometry())) { area = screen->availableGeometry(); break; }
        }
        if (area.isNull() && QGuiApplication::primaryScreen()) area = QGuiApplication::primaryScreen()->availableGeometry();
        if (area.isNull()) return;
        window->setPosition(std::clamp(window->x(), area.left(), qMax(area.left(), area.right() - window->width()+1)),
            std::clamp(window->y(), area.top(), qMax(area.top(), area.bottom() - window->height()+1)));
    };
    EdgeSnapFilter edgeSnap(window, window);
    window->installEventFilter(&edgeSnap);
    if (windows && config.restoreWindowPosition) window->setPosition(config.windowX, config.windowY);
    fitOnScreen();
    QObject::connect(&application, &QGuiApplication::screenRemoved, window, [fitOnScreen] { fitOnScreen(); });
    const auto observeScreen = [window, fitOnScreen](QScreen *screen) {
        QObject::connect(screen, &QScreen::availableGeometryChanged, window, [window, fitOnScreen] { QTimer::singleShot(0, window, fitOnScreen); });
        QObject::connect(screen, &QScreen::logicalDotsPerInchChanged, window, [window, fitOnScreen] { QTimer::singleShot(0, window, fitOnScreen); });
    };
    for (auto *screen : QGuiApplication::screens()) observeScreen(screen);
    QObject::connect(&application, &QGuiApplication::screenAdded, window, observeScreen);
    QObject::connect(&controller, &app::DashboardController::panelScaleChanged, window, [window, fitOnScreen] {
        QTimer::singleShot(0, window, fitOnScreen);
    });
    auto showPanel = [window, fitOnScreen] {
        fitOnScreen();
        window->show();
        window->raise();
        window->requestActivate(); // Only connected to explicit user actions and second launch.
    };
    QLocalServer server;
    QLocalServer::removeServer(serverName); // The per-directory lock proves no live owner remains.
    server.setSocketOptions(QLocalServer::UserAccessOption);
    if (!server.listen(serverName)) {
        QMessageBox::critical(nullptr, QStringLiteral("Aiomon"), QStringLiteral("无法建立本地单实例通信。"));
        return 4;
    }
    QObject::connect(&server, &QLocalServer::newConnection, &application, [&] {
        while (auto *client = server.nextPendingConnection()) {
            auto respond = [client, showPanel] {
                if (!client->canReadLine())
                    return;
                if (client->readLine(16).trimmed() == "show") {
                    showPanel();
                    client->write("ok\n");
                }
                client->disconnectFromServer();
            };
            QObject::connect(client, &QLocalSocket::readyRead, client, respond);
            QObject::connect(client, &QLocalSocket::disconnected, client, &QObject::deleteLater);
            QTimer::singleShot(2000, client, &QLocalSocket::abort);
            respond();
        }
    });

    QSystemTrayIcon tray(application.windowIcon());
    tray.setToolTip(QStringLiteral("Aiomon"));
    QMenu trayMenu;
    QAction *showAction = trayMenu.addAction(QStringLiteral("隐藏面板"));
    QAction *topAction = trayMenu.addAction(QStringLiteral("置顶请求"));
    topAction->setCheckable(true);
    topAction->setChecked(controller.alwaysOnTop());
    QAction *settingsAction = trayMenu.addAction(QStringLiteral("设置"));
    trayMenu.addSeparator();
    QAction *quitAction = trayMenu.addAction(QStringLiteral("退出"));
    tray.setContextMenu(&trayMenu);
    QObject::connect(showAction, &QAction::triggered, window, [window, showPanel] {
        if (window->isVisible() && QSystemTrayIcon::isSystemTrayAvailable())
            window->hide();
        else
            showPanel();
    });
    QObject::connect(window, &QWindow::visibleChanged, showAction, [showAction](bool visible) {
        showAction->setText(visible ? QStringLiteral("隐藏面板") : QStringLiteral("显示面板"));
    });
    QObject::connect(&tray, &QSystemTrayIcon::activated, window,
                     [showPanel](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::DoubleClick)
            showPanel();
    });
    QObject::connect(topAction, &QAction::toggled, &controller, &app::DashboardController::setAlwaysOnTop);
    QObject::connect(&controller, &app::DashboardController::alwaysOnTopChanged, topAction,
                     [&controller, topAction] { topAction->setChecked(controller.alwaysOnTop()); });
    QObject::connect(settingsAction, &QAction::triggered, window, [window] {
        window->show();
        QMetaObject::invokeMethod(window, "openSettings");
    });
    QObject::connect(quitAction, &QAction::triggered, &application, &QApplication::quit);
    QObject::connect(&controller, &app::DashboardController::quitRequested, &application, &QApplication::quit);
    QObject::connect(&controller, &app::DashboardController::moveRequested, window, [window] {
        window->startSystemMove();
    });
    QObject::connect(&application, &QApplication::aboutToQuit, [&] {
        config = controller.configuration();
        if (windows) {
            config.restoreWindowPosition = true;
            config.windowX = window->x(); config.windowY = window->y();
        }
        QString saveError;
        if (!services::writeConfig(paths.configFile, config, &saveError))
            qWarning("Aiomon: configuration save failed (file left intact).");
        tray.hide();
        services::appendDiagnostic(paths.logFile, services::LogEvent::Stopped);
    });
    if (trayAvailable)
        tray.show();
    // Qt re-adds the native icon on TaskbarCreated (Explorer restart). Also keep
    // a visible recovery entry if a tray host disappears, including on Linux.
    QTimer trayWatch;
    trayWatch.setInterval(5000);
    QObject::connect(&trayWatch, &QTimer::timeout, window, [&] {
        if (QSystemTrayIcon::isSystemTrayAvailable()) { if (!tray.isVisible()) tray.show(); }
        else { if (tray.isVisible()) tray.hide(); if (!window->isVisible()) { fitOnScreen(); window->show(); } }
    });
    trayWatch.start();
    window->show();
    return application.exec();
}
