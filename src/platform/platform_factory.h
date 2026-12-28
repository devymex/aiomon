#pragma once

#include "platform/system_collector.h"

#include <memory>

namespace aiomon::platform {

std::unique_ptr<SystemCollector> createSystemCollector();

} // namespace aiomon::platform

