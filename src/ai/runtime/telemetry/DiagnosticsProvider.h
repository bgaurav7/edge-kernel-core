#pragma once

#include <mutex>
#include <string>
#include <vector>

namespace cortexkernel::ai::runtime {

struct TraceEvent {
  std::string name;
  uint64_t timestamp_ns;
  std::string metadata;
};

/**
 * DiagnosticsProvider: Structured runtime diagnostics infrastructure.
 * Provides request graphs and scheduler timelines.
 */
class DiagnosticsProvider {
 public:
  DiagnosticsProvider() = default;

  void log_event(const std::string& name, const std::string& metadata = "");

  // Snapshot for crash triage or profiling
  std::vector<TraceEvent> get_recent_events(size_t limit = 100) const;

 private:
  mutable std::mutex mutex_;
  std::vector<TraceEvent> events_;
  static constexpr size_t kMaxBufferSize = 1000;
};

}  // namespace cortexkernel::ai::runtime
