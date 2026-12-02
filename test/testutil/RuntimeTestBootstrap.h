#pragma once

#include <memory>

#include "ai/runtime/governance/DeviceConstraints.h"
#include "ai/runtime/host/RuntimeHost.h"

#ifdef LITEKERNEL_WITH_LITERTLM
#include "LiteRtLmBackendAdapter.h"
#endif

namespace TestUtil {

inline void ensureRuntimeBootstrapped() {
  static bool bootstrapped = false;
  if (bootstrapped) return;

  auto& host = ::litekernel::ai::runtime::RuntimeHost::instance();

#ifdef LITEKERNEL_WITH_LITERTLM
  if (!host.hasBackend()) {
    host.setBackend(
        std::make_unique<::litekernel::litertlm::LiteRtLmBackendAdapter>());
  }
#endif

  host.initialize();

  ::litekernel::ai::runtime::DeviceConstraints constraints;
  constraints.device_class =
      ::litekernel::ai::runtime::DeviceConstraints::DeviceClass::HIGH_END;
  host.configureDeviceConstraints(constraints);
  bootstrapped = true;
}

}  // namespace TestUtil
