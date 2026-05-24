#pragma once

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <vector>

namespace cortexkernel::ai::runtime {

/**
 * Represents a node in the hierarchical cancellation tree.
 * Hierarchy: Agent -> Workflow -> Tool -> Inference
 */
class CancellationScope : public std::enable_shared_from_this<CancellationScope> {
 public:
  static std::shared_ptr<CancellationScope> create(
      const std::string& name,
      std::shared_ptr<CancellationScope> parent = nullptr);

  ~CancellationScope();

  const std::string& name() const { return name_; }

  // Check if this scope or any of its parents are cancelled.
  bool isCancelled() const;

  // Request cancellation for this scope and all its descendants.
  void cancel();

  // Register a callback to be executed when this scope is cancelled.
  // If already cancelled, it's executed immediately.
  void onCancelled(std::function<void()> callback);

 private:
  explicit CancellationScope(std::string name, std::shared_ptr<CancellationScope> parent);

  const std::string name_;
  mutable std::mutex mutex_;
  std::weak_ptr<CancellationScope> parent_;
  std::vector<std::shared_ptr<CancellationScope>> children_;
  std::vector<std::function<void()>> callbacks_;
  std::atomic<bool> cancelled_{false};
};

}  // namespace cortexkernel::ai::runtime
