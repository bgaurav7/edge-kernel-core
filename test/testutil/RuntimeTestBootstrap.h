#pragma once

#include <memory>

#include "ai/runtime/governance/DeviceConstraints.h"
#include "ai/runtime/host/RuntimeHost.h"

#ifdef EDGEKERNEL_WITH_LITERTLM
#include "LiteRtLmBackendAdapter.h"
#endif

namespace TestUtil {

inline void ensureRuntimeBootstrapped() {
  static bool bootstrapped = false;
  if (bootstrapped) return;

  auto& host = ::edgekernel::ai::runtime::RuntimeHost::instance();

#ifdef EDGEKERNEL_WITH_LITERTLM
  if (!host.hasBackend()) {
    host.setBackend(
        std::make_unique<::edgekernel::litertlm::LiteRtLmBackendAdapter>());
  }
#endif

  host.initialize();

  ::edgekernel::ai::runtime::DeviceConstraints constraints;
  constraints.device_class =
      ::edgekernel::ai::runtime::DeviceConstraints::DeviceClass::HIGH_END;
  host.configureDeviceConstraints(constraints);
  bootstrapped = true;
}

}  // namespace TestUtil
