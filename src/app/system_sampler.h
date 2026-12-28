#pragma once

#include "platform/system_collector.h"

#include <QObject>
#include <memory>
#include <functional>

namespace aiomon::app {

// Lives entirely on the sampling thread; no timer or collector is shared with QML.
class SystemSampler final : public QObject {
    Q_OBJECT
public:
    using Factory = std::function<std::unique_ptr<platform::SystemCollector>()>;
    explicit SystemSampler(Factory factory = {}) : factory_(std::move(factory)) {}

public slots:
    void start();
    void selectDisk(const QString &target) { if (collector_) collector_->setDiskTarget(target); }
    void selectNetwork(const QString &name) { if (collector_) collector_->setNetworkInterface(name); }

signals:
    void sampled(const aiomon::platform::SystemSnapshot &snapshot);

private:
    std::unique_ptr<platform::SystemCollector> collector_;
    Factory factory_;
};

} // namespace aiomon::app

