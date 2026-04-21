#include <cortexkernel/kernel/Kernel.h>

#include <string>
#include <utility>

namespace {

class KernelImpl final : public cortexkernel::kernel::Kernel {
public:
  KernelImpl() = default;

  std::string hello_world() override { return std::string("Hello from CortexKernel"); }
};

} // namespace

namespace cortexkernel::kernel {

std::shared_ptr<Kernel> Kernel::make() { return std::make_shared<KernelImpl>(); }

} // namespace cortexkernel::kernel
