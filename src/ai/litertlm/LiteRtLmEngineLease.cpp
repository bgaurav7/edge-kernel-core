#include "LiteRtLmEngineLease.h"

#ifdef LITEKERNEL_WITH_LITERTLM
#include "LiteRtLmEnginePool.h"

namespace litekernel::litertlm {

LiteRtLmEngineLease::LiteRtLmEngineLease(LiteRtLmEngineEntry* entry,
                                         LiteRtLmEnginePool* pool)
    : entry_(entry), pool_(pool) {}

LiteRtLmEngineLease::~LiteRtLmEngineLease() {
  if (entry_ && pool_) {
    pool_->releaseLease(entry_);
  }
}

LiteRtLmEngineLease::LiteRtLmEngineLease(LiteRtLmEngineLease&& other) noexcept
    : entry_(other.entry_), pool_(other.pool_) {
  other.entry_ = nullptr;
  other.pool_ = nullptr;
}

LiteRtLmEngineLease& LiteRtLmEngineLease::operator=(
    LiteRtLmEngineLease&& other) noexcept {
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

::litert::lm::Engine* LiteRtLmEngineLease::engine() const {
  return entry_ ? entry_->engine.get() : nullptr;
}

bool LiteRtLmEngineLease::valid() const {
  return entry_ != nullptr && entry_->engine != nullptr;
}

}  // namespace litekernel::litertlm

#endif  // LITEKERNEL_WITH_LITERTLM
