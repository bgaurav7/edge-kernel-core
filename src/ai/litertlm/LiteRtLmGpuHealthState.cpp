#include "LiteRtLmGpuHealthState.h"

#ifdef CK_WITH_LITERTLM

namespace cortexkernel::litertlm {

GpuHealthState& processGpuHealthState() noexcept {
  static GpuHealthState instance;
  return instance;
}

}  // namespace cortexkernel::litertlm

#endif  // CK_WITH_LITERTLM
