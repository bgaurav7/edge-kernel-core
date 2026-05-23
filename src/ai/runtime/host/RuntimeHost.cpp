#include "RuntimeHost.h"

#include "../events/RuntimeEventBus.h"
#include "../sessions/SessionCoordinator.h"

namespace cortexkernel::core::ai::runtime {

RuntimeHost& RuntimeHost::instance() {
  static RuntimeHost host;
  return host;
}

RuntimeHost::RuntimeHost()
    : event_bus_(std::make_unique<RuntimeEventBus>()),
      sessions_(std::make_unique<SessionCoordinator>()) {}

RuntimeHost::~RuntimeHost() = default;

void RuntimeHost::initialize() {
  std::lock_guard<std::mutex> lock(mutex_);
  if (initialized_) return;
  // Initialize future subsystems here
  initialized_ = true;
}

void RuntimeHost::shutdown() {
  std::lock_guard<std::mutex> lock(mutex_);
  if (!initialized_) return;
  // Shutdown future subsystems here
  initialized_ = false;
}

RuntimeEventBus& RuntimeHost::eventBus() {
  return *event_bus_;
}

SessionCoordinator& RuntimeHost::sessions() {
  return *sessions_;
}

}  // namespace cortexkernel::core::ai::runtime
