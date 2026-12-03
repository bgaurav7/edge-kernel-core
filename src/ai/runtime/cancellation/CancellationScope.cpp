#include "CancellationScope.h"

#include <algorithm>
#include <string>

namespace edgekernel::ai::runtime {

std::shared_ptr<CancellationScope> CancellationScope::create(
    const std::string& name, std::shared_ptr<CancellationScope> parent) {
  auto scope =
      std::shared_ptr<CancellationScope>(new CancellationScope(name, parent));
  if (parent) {
    std::lock_guard<std::mutex> lock(parent->mutex_);
    auto& siblings = parent->children_;
    siblings.erase(std::remove_if(siblings.begin(), siblings.end(),
                                  [](const auto& c) { return c.expired(); }),
                   siblings.end());
    siblings.push_back(scope);
    // cancel() will not visit this child if it has already run.
    if (parent->cancelled_.load(std::memory_order_relaxed)) {
      scope->cancelled_.store(true, std::memory_order_release);
    }
  }
  return scope;
}

CancellationScope::CancellationScope(std::string name,
                                     std::shared_ptr<CancellationScope> parent)
    : name_(std::move(name)), parent_(parent) {}

bool CancellationScope::isCancelled() const {
  if (cancelled_.load(std::memory_order_acquire)) return true;
  std::shared_ptr<CancellationScope> p = parent_.lock();
  if (p) return p->isCancelled();
  return false;
}

void CancellationScope::cancel() {
  std::vector<std::function<void()>> to_call;
  std::vector<std::weak_ptr<CancellationScope>> snapshot;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (cancelled_.load(std::memory_order_relaxed)) return;
    cancelled_.store(true, std::memory_order_release);

    to_call = std::move(callbacks_);
    snapshot = children_;
  }

  // Execute local callbacks
  for (auto& cb : to_call) {
    cb();
  }

  // Propagate down to children
  for (auto& weak_child : snapshot) {
    if (auto child = weak_child.lock()) child->cancel();
  }
}

void CancellationScope::onCancelled(std::function<void()> callback) {
  {
    // The flag is checked under the same lock cancel() takes the callbacks
    // under, so a callback is either stored in time or run here.
    std::lock_guard<std::mutex> lock(mutex_);
    if (!cancelled_.load(std::memory_order_relaxed)) {
      callbacks_.push_back(std::move(callback));
      return;
    }
  }
  callback();
}

}  // namespace edgekernel::ai::runtime
