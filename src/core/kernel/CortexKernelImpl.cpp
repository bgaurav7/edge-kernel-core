#include <cortexkernel/core/Kernel.h>

#include <memory>
#include <string>

namespace {

class KernelImpl final : public cortexkernel::core::Kernel {
 public:
  KernelImpl() = default;
  std::string hello_world() override { return "Hello from CortexKernel"; }
};

}  // namespace

namespace cortexkernel::core {

std::shared_ptr<Kernel> Kernel::make() {
  return std::make_shared<KernelImpl>();
}

}  // namespace cortexkernel::core
