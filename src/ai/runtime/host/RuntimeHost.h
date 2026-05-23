#pragma once

#include <memory>
#include <mutex>

namespace cortexkernel::core::ai::runtime {

class RuntimeEventBus;
class SessionCoordinator;

// Process-global root for the AI runtime platform.
// In Phase 1, this mostly serves as architectural scaffolding to claim ownership
// of runtime concepts (scheduling, telemetry, event bus) away from backends.
// It exposes access points without forcing immediate rewrites.
class RuntimeHost {
 public:
  static RuntimeHost& instance();

  // Lifecycle
  void initialize();
  void shutdown();

  RuntimeEventBus& eventBus();
  SessionCoordinator& sessions();

 private:
  RuntimeHost();
  ~RuntimeHost();

  RuntimeHost(const RuntimeHost&) = delete;
  RuntimeHost& operator=(const RuntimeHost&) = delete;

  std::mutex mutex_;
  bool initialized_ = false;
  std::unique_ptr<RuntimeEventBus> event_bus_;
  std::unique_ptr<SessionCoordinator> sessions_;
};

}  // namespace cortexkernel::core::ai::runtime
