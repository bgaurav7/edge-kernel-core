#define DOCTEST_CONFIG_IMPLEMENT
#include <doctest/doctest.h>

#include "ai/runtime/governance/DeviceConstraints.h"
#include "ai/runtime/host/RuntimeHost.h"

#ifdef EDGEKERNEL_WITH_LITERTLM
#include "ai/litertlm/LiteRtLmBackendAdapter.h"
#endif

// An exception from the test runner should end the process.
// NOLINTNEXTLINE(bugprone-exception-escape)
int main(int argc, char** argv) {
  doctest::Context context;
  context.applyCommandLine(argc, argv);

  auto& host = edgekernel::ai::runtime::RuntimeHost::instance();

#ifdef EDGEKERNEL_WITH_LITERTLM
  host.setBackend(
      std::make_unique<::edgekernel::litertlm::LiteRtLmBackendAdapter>());
#endif

  host.initialize();

  edgekernel::ai::runtime::DeviceConstraints constraints;
  constraints.device_class =
      edgekernel::ai::runtime::DeviceConstraints::DeviceClass::HIGH_END;
  host.configureDeviceConstraints(constraints);

  int res = context.run();

  if (context.shouldExit()) {
    return res;
  }

  return res;
}
