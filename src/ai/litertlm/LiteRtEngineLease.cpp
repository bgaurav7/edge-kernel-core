#include "LiteRtEngineLease.h"

#ifdef CK_WITH_LITERTLM
#include "LiteRtEnginePool.h"

namespace cortexkernel::litertlm {

LiteRtEngineLease::LiteRtEngineLease(LiteRtEngineEntry* entry, LiteRtEnginePool* pool)
    : entry_(entry), pool_(pool) {}

LiteRtEngineLease::~LiteRtEngineLease() {
  if (entry_ && pool_) {
    pool_->releaseLease(entry_);
  }
}

LiteRtEngineLease::LiteRtEngineLease(LiteRtEngineLease&& other) noexcept
    : entry_(other.entry_), pool_(other.pool_) {
  other.entry_ = nullptr;
  other.pool_ = nullptr;
}

LiteRtEngineLease& LiteRtEngineLease::operator=(LiteRtEngineLease&& other) noexcept {
  if (this != &other) {
    if (entry_ && pool_) {
      pool_->releaseLease(entry_);
    }
    entry_ = other.entry_;
    pool_ = other.pool_;
    other.entry_ = nullptr;
    other.pool_ = nullptr;
  }
  return *this;
}

::litert::lm::Engine* LiteRtEngineLease::engine() const {
  return entry_ ? entry_->engine.get() : nullptr;
}

bool LiteRtEngineLease::valid() const { return entry_ != nullptr && entry_->engine != nullptr; }

}  // namespace cortexkernel::litertlm

#endif  // CK_WITH_LITERTLM
