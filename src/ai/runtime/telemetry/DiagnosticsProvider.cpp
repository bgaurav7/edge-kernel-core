#include "DiagnosticsProvider.h"
#include <chrono>

namespace cortexkernel::ai::runtime {

void DiagnosticsProvider::log_event(const std::string& name,
                                    const std::string& metadata) {
  std::lock_guard<std::mutex> lock(mutex_);
  
  uint64_t ts = std::chrono::duration_cast<std::chrono::nanoseconds>(
                    std::chrono::system_clock::now().time_since_epoch())
                    .count();
                    
  events_.push_back({name, ts, metadata});
  
  if (events_.size() > kMaxBufferSize) {
    // Simple ring buffer-ish behavior
    events_.erase(events_.begin());
  }
}

std::vector<TraceEvent> DiagnosticsProvider::get_recent_events(size_t limit) const {
  std::lock_guard<std::mutex> lock(mutex_);
  size_t count = std::min(limit, events_.size());
  return std::vector<TraceEvent>(events_.end() - static_cast<long>(count),
                                 events_.end());
}

}  // namespace cortexkernel::ai::runtime
