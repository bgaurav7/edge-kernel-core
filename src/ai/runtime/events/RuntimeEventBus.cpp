#include "RuntimeEventBus.h"

namespace cortexkernel::core::ai::runtime {

void RuntimeEventBus::publish(const RuntimeEvent& event) {
  std::lock_guard<std::mutex> lock(mutex_);
  for (const auto& listener : listeners_) {
    listener(event);
  }
}

void RuntimeEventBus::subscribe(Listener listener) {
  std::lock_guard<std::mutex> lock(mutex_);
  listeners_.push_back(std::move(listener));
}

}  // namespace cortexkernel::core::ai::runtime
