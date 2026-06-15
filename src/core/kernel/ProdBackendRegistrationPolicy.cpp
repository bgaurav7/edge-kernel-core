#include "ProdBackendRegistrationPolicy.h"
#include "ai/runtime/orchestration/BackendCapabilityRegistry.h"

#ifdef CK_WITH_LITERTLM
#include "ai/litertlm/LiteRtLmBackendAdapter.h"
#endif

namespace cortexkernel::core::kernel {

void ProdBackendRegistrationPolicy::registerBackends(
    cortexkernel::ai::runtime::BackendCapabilityRegistry& registry) {
#ifdef CK_WITH_LITERTLM
  registry.registerAdapter(
      std::make_shared<::cortexkernel::litertlm::LiteRtLmBackendAdapter>());
#endif
  // LlamaCpp is intentionally omitted in production profiles.
}

}  // namespace cortexkernel::core::kernel
