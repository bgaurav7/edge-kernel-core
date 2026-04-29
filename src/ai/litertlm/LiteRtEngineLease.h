#pragma once

#ifdef CK_WITH_LITERTLM
#include "runtime/engine/engine.h"

namespace cortexkernel::litertlm {

struct LiteRtEngineEntry;
class LiteRtEnginePool;

// RAII handle for a loaded engine. Destructor decrements the pool ref-count.
// Non-copyable, movable.
class LiteRtEngineLease {
 public:
  LiteRtEngineLease() = default;
  LiteRtEngineLease(LiteRtEngineEntry* entry, LiteRtEnginePool* pool);
  ~LiteRtEngineLease();

  LiteRtEngineLease(const LiteRtEngineLease&) = delete;
  LiteRtEngineLease& operator=(const LiteRtEngineLease&) = delete;

  LiteRtEngineLease(LiteRtEngineLease&&) noexcept;
  LiteRtEngineLease& operator=(LiteRtEngineLease&&) noexcept;

  ::litert::lm::Engine* engine() const;
  bool valid() const;

 private:
  LiteRtEngineEntry* entry_ = nullptr;
  LiteRtEnginePool* pool_ = nullptr;
};

}  // namespace cortexkernel::litertlm

#endif  // CK_WITH_LITERTLM
