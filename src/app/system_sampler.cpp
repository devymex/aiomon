#include "app/system_sampler.h"

#include "platform/platform_factory.h"

#include <QTimer>

namespace aiomon::app {

void SystemSampler::start()
{
    if (collector_)
        return;
    collector_ = factory_ ? factory_() : platform::createSystemCollector();
    auto *timer = new QTimer(this);
    timer->setInterval(1000);
    connect(timer, &QTimer::timeout, this, [this] { emit sampled(collector_->sample()); });
    timer->start();
    emit sampled(collector_->sample());
}

} // namespace aiomon::app
