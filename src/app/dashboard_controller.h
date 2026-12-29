#pragma once

#include "platform/system_collector.h"
#include "services/data_service.h"
#include "app/system_sampler.h"

#include <QDateTime>
#include <QObject>
#include <QTimer>
#include <QThread>
#include <QVariantList>

namespace aiomon::app {

class DashboardController final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString timeText READ timeText NOTIFY changed)
    Q_PROPERTY(QString dateText READ dateText NOTIFY changed)
    Q_PROPERTY(QString cpuText READ cpuText NOTIFY changed)
    Q_PROPERTY(QString memoryText READ memoryText NOTIFY changed)
    Q_PROPERTY(QString diskText READ diskText NOTIFY changed)
    Q_PROPERTY(QString networkText READ networkText NOTIFY changed)
    Q_PROPERTY(bool alwaysOnTop READ alwaysOnTop WRITE setAlwaysOnTop NOTIFY alwaysOnTopChanged)
    Q_PROPERTY(double panelScale READ panelScale WRITE setPanelScale NOTIFY panelScaleChanged)
    Q_PROPERTY(int hour READ hour NOTIFY changed)
    Q_PROPERTY(int minute READ minute NOTIFY changed)
    Q_PROPERTY(int second READ second NOTIFY changed)
    Q_PROPERTY(QString monthTitle READ monthTitle NOTIFY calendarChanged)
    Q_PROPERTY(int calendarYear READ calendarYear NOTIFY calendarChanged)
    Q_PROPERTY(int calendarMonth READ calendarMonth NOTIFY calendarChanged)
    Q_PROPERTY(QVariantList days READ days NOTIFY calendarChanged)
    Q_PROPERTY(QString cityName READ cityName NOTIFY weatherChanged)
    Q_PROPERTY(bool cityLookupBusy READ cityLookupBusy NOTIFY weatherChanged)
    Q_PROPERTY(QString cityLookupMessage READ cityLookupMessage NOTIFY weatherChanged)
    Q_PROPERTY(QVariantMap metrics READ metrics NOTIFY changed)
    Q_PROPERTY(QVariantList forecasts READ forecasts NOTIFY weatherChanged)
    Q_PROPERTY(QVariantMap currentWeather READ currentWeather NOTIFY weatherChanged)
    Q_PROPERTY(QString weatherUpdatedText READ weatherUpdatedText NOTIFY weatherChanged)
    Q_PROPERTY(QVariantList hours READ hours NOTIFY weatherChanged)
    Q_PROPERTY(QString weatherStatus READ weatherStatus NOTIFY weatherChanged)
    Q_PROPERTY(QString serviceDetails READ serviceDetails NOTIFY weatherChanged)
    Q_PROPERTY(QVariantMap settings READ settings NOTIFY settingsChanged)
    Q_PROPERTY(QString settingsMessage READ settingsMessage NOTIFY settingsChanged)
    Q_PROPERTY(double backgroundOpacity READ backgroundOpacity NOTIFY settingsChanged)
    Q_PROPERTY(double cityHour READ cityHour NOTIFY weatherChanged)
    Q_PROPERTY(bool demoMode READ demoMode CONSTANT)

public:
    explicit DashboardController(const QString &cityName, QObject *parent = nullptr, SystemSampler::Factory factory = {}, bool demoMode = false,
        services::DataService::Now now = [] { return QDateTime::currentDateTimeUtc(); });
    ~DashboardController() override;

    QString timeText() const { return timeText_; }
    QString dateText() const { return dateText_; }
    QString cpuText() const { return cpuText_; }
    QString memoryText() const { return memoryText_; }
    QString diskText() const { return diskText_; }
    QString networkText() const { return networkText_; }
    bool alwaysOnTop() const { return alwaysOnTop_; }
    double panelScale() const { return panelScale_; }
    int hour() const { return now_.time().hour(); }
    int minute() const { return now_.time().minute(); }
    int second() const { return now_.time().second(); }
    QString monthTitle() const { return month_.toString(QStringLiteral("yyyy / MM")); }
    int calendarYear() const { return month_.year(); }
    int calendarMonth() const { return month_.month(); }
    QVariantList days() const { return days_; }
    QString cityName() const { return cityName_; }
    bool cityLookupBusy() const;
    QString cityLookupMessage() const;
    QVariantMap metrics() const { return metrics_; }
    QVariantList forecasts() const { return forecasts_; }
    QVariantMap currentWeather() const { return currentWeather_; }
    QString weatherUpdatedText() const { return weatherUpdatedText_; }
    QVariantList hours() const { return hours_; }
    QString weatherStatus() const;
    QString serviceDetails() const;
    QVariantMap settings() const;
    QString settingsMessage() const { return settingsMessage_; }
    double backgroundOpacity() const { return config_.backgroundOpacity; }
    double cityHour() const;
    bool demoMode() const { return demoMode_; }
    void initialize(const services::AppPaths &paths, const services::AppConfig &config, services::HttpClient *http = nullptr);
    services::AppConfig configuration() const;

public slots:
    void refresh();
    void setAlwaysOnTop(bool enabled);
    void setPanelScale(double scale);
    void setBackgroundOpacity(double opacity);
    void moveMonth(int delta);
    void goToday();
    void pickDay(int index);
    void requestQuit();
    void startWindowMove();
    void nextDisk();
    void checkUpdates();
    void refreshData();
    void lookupCity(bool onlyIfMissing = false);
    bool applySettings(const QVariantMap &values, const QString &key, bool clearKey);

signals:
    void changed();
    void alwaysOnTopChanged();
    void panelScaleChanged();
    void calendarChanged();
    void quitRequested();
    void moveRequested();
    void weatherChanged();
    void dataError(const QString &message);
    void settingsChanged();
    void diskSelected(const QString &target);
    void networkSelected(const QString &name);

private:
    void updateClock();
    void applySnapshot(const platform::SystemSnapshot &snapshot);
    void rebuildCalendar();
    void rebuildWeather();

    QThread samplingThread_;
    QTimer timer_;
    QString cityName_;
    QString timeText_ = QStringLiteral("--:--");
    QString dateText_;
    QString cpuText_ = QStringLiteral("—");
    QString memoryText_ = QStringLiteral("—");
    QString diskText_ = QStringLiteral("—");
    QString networkText_ = QStringLiteral("—");
    bool alwaysOnTop_ = false;
    double panelScale_ = 1.0;
    QDateTime now_;
    QDate month_;
    QDate selected_;
    QDate today_;
    bool followingToday_ = true;
    QVariantList days_;
    QVariantMap metrics_;
    QVariantList cpuHistory_, memoryHistory_, diskReadHistory_, diskWriteHistory_, rxHistory_, txHistory_;
    QStringList diskTargets_, interfaces_;
    QString diskTarget_, networkTarget_;
    services::AppPaths paths_;
    services::AppConfig config_;
    services::Credentials credentials_;
    std::unique_ptr<services::QtHttpClient> http_;
    std::unique_ptr<services::DataService> data_;
    QTimer refreshTimer_;
    QVariantList forecasts_, hours_;
    QVariantMap currentWeather_;
    QString weatherUpdatedText_;
    QString settingsMessage_;
    QStringList pendingDataErrors_;
    bool credentialReadFailed_ = false;
    qint64 weatherMinute_ = -1;
    bool demoMode_ = false;
    services::DataService::Now nowProvider_;
};

} // namespace aiomon::app

