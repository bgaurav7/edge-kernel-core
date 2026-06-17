#pragma once

#include <atomic>
#include <chrono>
#include <mutex>
#include <string>
#include <unordered_map>

namespace cortexkernel::ai::runtime {

/**
 * TelemetryManager: Canonical runtime telemetry infrastructure.
 * Low-overhead metrics aggregation for mobile AI workloads.
 */
class TelemetryManager {
 public:
  TelemetryManager() = default;

  void record_counter(const std::string& name, double delta = 1.0);
  void record_gauge(const std::string& name, double value);
  void record_latency(const std::string& name, std::chrono::milliseconds ms);

  // Common AI metrics helper
  void record_ttft(std::chrono::milliseconds ms);
  void record_tps(double tokens_per_second);

  std::unordered_map<std::string, double> get_snapshot() const;

 private:
  mutable std::mutex mutex_;
  std::unordered_map<std::string, double> metrics_;
};

}  // namespace cortexkernel::ai::runtime
