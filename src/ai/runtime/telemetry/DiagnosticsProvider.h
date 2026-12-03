#pragma once

#include <array>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace edgekernel::ai::runtime {

// Structured trace event. Metadata is a key-value map to avoid parse-on-read.
struct TraceEvent {
  std::string name;
  uint64_t timestamp_ns;
  std::unordered_map<std::string, std::string> metadata;
};

/**
 * DiagnosticsProvider: Structured runtime diagnostics infrastructure.
 *
 * Uses a fixed-size circular buffer (O(1) insert, no heap realloc on overflow).
 * Hot-path tracing is guarded by a compile-time flag: in release builds
 * (NDEBUG), only important events (errors, session lifecycle) are recorded.
 * Enable verbose tracing explicitly with
 * EDGEKERNEL_RUNTIME_VERBOSE_DIAGNOSTICS=1.
 */
class DiagnosticsProvider {
 public:
  DiagnosticsProvider() = default;

  // Record an event. In release builds, scheduler tick events are no-ops unless
  // EDGEKERNEL_RUNTIME_VERBOSE_DIAGNOSTICS is defined.
  void log_event(const std::string& name,
                 std::unordered_map<std::string, std::string> metadata = {});

  // Snapshot the most recent `limit` events (up to kMaxBufferSize).
  std::vector<TraceEvent> get_recent_events(size_t limit = 100) const;

  // True if verbose (scheduler tick) diagnostics are active.
  static bool verbose_enabled() noexcept;

 private:
  static constexpr size_t kMaxBufferSize = 1024;

  mutable std::mutex mutex_;
  std::array<TraceEvent, kMaxBufferSize> ring_;
  size_t write_idx_ = 0;  // next slot to write
  size_t count_ = 0;      // number of valid entries (≤ kMaxBufferSize)
};

}  // namespace edgekernel::ai::runtime
