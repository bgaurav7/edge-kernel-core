#include "DiagnosticsProvider.h"

#include <chrono>
#include <cstdint>
#include <cstdlib>

namespace edgekernel::ai::runtime {

// Scheduler tick events (queued, dequeue, execute_start, execute_success) are
// gated behind this flag. They fire on every inference request — disabling them
// in release builds eliminates the four-mutex + string-alloc tax per request.
// Define EDGEKERNEL_RUNTIME_VERBOSE_DIAGNOSTICS at compile time to re-enable.
#if defined(EDGEKERNEL_RUNTIME_VERBOSE_DIAGNOSTICS)
static constexpr bool kVerboseDiagnostics = true;
#elif !defined(NDEBUG)
static constexpr bool kVerboseDiagnostics = true;
#else
static constexpr bool kVerboseDiagnostics = false;
#endif

// Scheduler tick event name prefixes that are suppressed in release builds.
static bool is_scheduler_tick(const std::string& name) noexcept {
  return name.rfind("scheduler.", 0) == 0 &&
         name != "scheduler.skip_cancelled" &&
         name != "scheduler.execute_terminal" &&
         name != "scheduler.backpressure_applied";
}

bool DiagnosticsProvider::verbose_enabled() noexcept {
  return kVerboseDiagnostics;
}

void DiagnosticsProvider::log_event(
    const std::string& name,
    std::unordered_map<std::string, std::string> metadata) {
  if (!kVerboseDiagnostics && is_scheduler_tick(name)) return;

  uint64_t ts = static_cast<uint64_t>(
      std::chrono::duration_cast<std::chrono::nanoseconds>(
          std::chrono::system_clock::now().time_since_epoch())
          .count());

  std::lock_guard<std::mutex> lock(mutex_);
  ring_[write_idx_] = TraceEvent{name, ts, std::move(metadata)};
  write_idx_ = (write_idx_ + 1) % kMaxBufferSize;
  if (count_ < kMaxBufferSize) ++count_;
}

std::vector<TraceEvent> DiagnosticsProvider::get_recent_events(
    size_t limit) const {
  std::lock_guard<std::mutex> lock(mutex_);
  const size_t n = std::min(limit, count_);
  std::vector<TraceEvent> result;
  result.reserve(n);

  // Walk backwards from the most recent write (write_idx_ - 1).
  for (size_t i = 0; i < n; ++i) {
    size_t idx = (write_idx_ + kMaxBufferSize - 1 - i) % kMaxBufferSize;
    result.push_back(ring_[idx]);
  }
  // Reverse so oldest-first ordering is preserved.
  std::reverse(result.begin(), result.end());
  return result;
}

}  // namespace edgekernel::ai::runtime
