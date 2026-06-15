#pragma once

#include "ai/runtime/host/RuntimeHost.h"

namespace cortexkernel::core::kernel {

class ProdBackendRegistrationPolicy : public cortexkernel::ai::runtime::IBackendRegistrationPolicy {
 public:
  void registerBackends(cortexkernel::ai::runtime::BackendCapabilityRegistry& registry) override;
};

}  // namespace cortexkernel::core::kernel
