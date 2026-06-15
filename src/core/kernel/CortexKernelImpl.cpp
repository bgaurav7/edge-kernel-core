#include <cortexkernel/core/Kernel.h>

#include <string>
#include <memory>

#include "ai/runtime/host/RuntimeHost.h"
#include "ProdBackendRegistrationPolicy.h"

namespace {

class KernelImpl final : public cortexkernel::core::Kernel {
 public:
  KernelImpl() {
    cortexkernel::ai::runtime::RuntimeHost::instance().setRegistrationPolicy(
        std::make_unique<cortexkernel::core::kernel::ProdBackendRegistrationPolicy>());
  }

  std::string hello_world() override { return "Hello from CortexKernel"; }
};

}  // namespace

namespace cortexkernel::core {

std::shared_ptr<Kernel> Kernel::make() {
  return std::make_shared<KernelImpl>();
}

}  // namespace cortexkernel::core
