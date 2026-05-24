#include "TelemetryManager.h"
#include "RuntimeTelemetryIds.h"

namespace cortexkernel::ai::runtime {

void TelemetryManager::record_counter(const std::string& name, double delta) {
  std::lock_guard<std::mutex> lock(mutex_);
  metrics_[name] += delta;
}

void TelemetryManager::record_gauge(const std::string& name, double value) {
  std::lock_guard<std::mutex> lock(mutex_);
  metrics_[name] = value;
}

void TelemetryManager::record_latency(const std::string& name,
                                      std::chrono::milliseconds ms) {
  // Simple latency tracking as a gauge for now; 
  // Phase 4 will introduce proper histograms.
  record_gauge(name, static_cast<double>(ms.count()));
}

void TelemetryManager::record_ttft(std::chrono::milliseconds ms) {
  record_latency(telemetry::metric::kInferenceTtftMs, ms);
}

void TelemetryManager::record_tps(double tokens_per_second) {
  record_gauge(telemetry::metric::kInferenceTps, tokens_per_second);
}

std::unordered_map<std::string, double> TelemetryManager::get_snapshot() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return metrics_;
}

}  // namespace cortexkernel::ai::runtime
