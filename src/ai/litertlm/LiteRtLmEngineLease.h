#pragma once

#ifdef LITEKERNEL_WITH_LITERTLM
#include "runtime/engine/engine.h"

namespace litekernel::litertlm {

struct LiteRtLmEngineEntry;
class LiteRtLmEnginePool;

// RAII handle for a loaded engine. Destructor decrements the pool ref-count.
// Non-copyable, movable.
class LiteRtLmEngineLease {
 public:
  LiteRtLmEngineLease() = default;
  LiteRtLmEngineLease(LiteRtLmEngineEntry* entry, LiteRtLmEnginePool* pool);
  ~LiteRtLmEngineLease();

  LiteRtLmEngineLease(const LiteRtLmEngineLease&) = delete;
  LiteRtLmEngineLease& operator=(const LiteRtLmEngineLease&) = delete;

  LiteRtLmEngineLease(LiteRtLmEngineLease&&) noexcept;
  LiteRtLmEngineLease& operator=(LiteRtLmEngineLease&&) noexcept;

  ::litert::lm::Engine* engine() const;
  bool valid() const;

 private:
  LiteRtLmEngineEntry* entry_ = nullptr;
  LiteRtLmEnginePool* pool_ = nullptr;
};

}  // namespace litekernel::litertlm

#endif  // LITEKERNEL_WITH_LITERTLM
