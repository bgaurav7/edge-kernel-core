#include "CancellationScope.h"
#include <string>

namespace litekernel::ai::runtime {

std::shared_ptr<CancellationScope> CancellationScope::create(
    const std::string& name,
    std::shared_ptr<CancellationScope> parent) {
  auto scope = std::shared_ptr<CancellationScope>(new CancellationScope(name, parent));
  if (parent) {
    std::lock_guard<std::mutex> lock(parent->mutex_);
    parent->children_.push_back(scope);
  }
  return scope;
}

CancellationScope::CancellationScope(std::string name, std::shared_ptr<CancellationScope> parent)
    : name_(std::move(name)), parent_(parent) {}

CancellationScope::~CancellationScope() {
  std::shared_ptr<CancellationScope> p = parent_.lock();
  if (p) {
    std::lock_guard<std::mutex> lock(p->mutex_);
    for (auto it = p->children_.begin(); it != p->children_.end(); ++it) {
      if (it->get() == this) {
        p->children_.erase(it);
        break;
      }
    }
  }
}

bool CancellationScope::isCancelled() const {
  if (cancelled_.load(std::memory_order_acquire)) return true;
  std::shared_ptr<CancellationScope> p = parent_.lock();
  if (p) return p->isCancelled();
  return false;
}

void CancellationScope::cancel() {
  std::vector<std::function<void()>> to_call;
  std::vector<std::shared_ptr<CancellationScope>> snapshot;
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
  for (auto& child : snapshot) {
    child->cancel();
  }
}

void CancellationScope::onCancelled(std::function<void()> callback) {
  if (isCancelled()) {
    callback();
    return;
  }
  std::lock_guard<std::mutex> lock(mutex_);
  callbacks_.push_back(std::move(callback));
}

}  // namespace litekernel::ai::runtime
