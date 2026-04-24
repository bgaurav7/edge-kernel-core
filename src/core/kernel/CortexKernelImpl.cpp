#include <cortexkernel/core/kernel/Kernel.h>

#include <string>

namespace {

class KernelImpl final : public cortexkernel::core::kernel::Kernel {
 public:
  KernelImpl() = default;

  std::string hello_world() override { return "Hello from CortexKernel"; }
};

}  // namespace

namespace cortexkernel::core::kernel {

std::shared_ptr<Kernel> Kernel::make() {
  return std::make_shared<KernelImpl>();
}

}  // namespace cortexkernel::core::kernel
