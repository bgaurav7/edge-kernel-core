#pragma once

#include <functional>
#include <mutex>
#include <string>
#include <vector>

namespace cortexkernel::ai::runtime {

enum class RuntimeEventType {
  REQUEST_STARTED,
  ADAPTER_SELECTED,
  DECODE_STARTED,
  SESSION_RECREATED,
  MODEL_LOADED,
  CANCELLATION,
  THERMAL_THROTTLED
};

struct RuntimeEvent {
  RuntimeEventType type;
  std::string source;   // Use constants from telemetry/RuntimeEventSources.h
  std::string details;
};

// Foundational runtime infrastructure for observability.
// Initial implementation is minimal, but paves the way for telemetry, diagnostics, and replay.
class RuntimeEventBus {
 public:
  using Listener = std::function<void(const RuntimeEvent&)>;

  void publish(const RuntimeEvent& event);
  void subscribe(Listener listener);

 private:
  std::mutex mutex_;
  std::vector<Listener> listeners_;
};

}  // namespace cortexkernel::ai::runtime
