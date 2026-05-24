#include "RuntimeHost.h"

#include "../events/RuntimeEventBus.h"
#include "../sessions/SessionCoordinator.h"
#include "../scheduler/GlobalInferenceScheduler.h"
#include "../governance/AdmissionController.h"

namespace cortexkernel::ai::runtime {

RuntimeHost& RuntimeHost::instance() {
  static RuntimeHost host;
  return host;
}

RuntimeHost::RuntimeHost()
    : event_bus_(std::make_unique<RuntimeEventBus>()),
      sessions_(std::make_unique<SessionCoordinator>()),
      scheduler_(std::make_unique<GlobalInferenceScheduler>()),
      admission_(std::make_unique<AdmissionController>()) {}

RuntimeHost::~RuntimeHost() {
  shutdown();
}

void RuntimeHost::initialize() {
  std::lock_guard<std::mutex> lock(mutex_);
  if (initialized_) return;
  // Initialize future subsystems here
  initialized_ = true;
}

void RuntimeHost::shutdown() {
  std::lock_guard<std::mutex> lock(mutex_);
  if (!initialized_) return;
  if (scheduler_) {
    scheduler_->shutdown();
  }
  initialized_ = false;
}

RuntimeEventBus& RuntimeHost::eventBus() {
  return *event_bus_;
}

SessionCoordinator& RuntimeHost::sessions() {
  return *sessions_;
}

GlobalInferenceScheduler& RuntimeHost::scheduler() {
  return *scheduler_;
}

AdmissionController& RuntimeHost::admission() {
  return *admission_;
}

void RuntimeHost::resetForTest() {
  std::lock_guard<std::mutex> lock(mutex_);
  if (scheduler_) {
    scheduler_->shutdown();
  }
  event_bus_ = std::make_unique<RuntimeEventBus>();
  sessions_ = std::make_unique<SessionCoordinator>();
  scheduler_ = std::make_unique<GlobalInferenceScheduler>();
  admission_ = std::make_unique<AdmissionController>();
  initialized_ = true;
}

}  // namespace cortexkernel::ai::runtime
