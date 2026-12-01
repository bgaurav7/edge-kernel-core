#include <litekernel/core/Kernel.h>

#include <string>

namespace {

class KernelImpl final : public litekernel::core::Kernel {
 public:
  KernelImpl() = default;

  std::string hello_world() override { return "Hello from LiteKernel"; }
};

}  // namespace

namespace litekernel::core {

std::shared_ptr<Kernel> Kernel::make() {
  return std::make_shared<KernelImpl>();
}

}  // namespace litekernel::core
