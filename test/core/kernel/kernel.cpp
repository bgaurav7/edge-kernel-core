#include <litekernel/core/Kernel.h>
#include <doctest/doctest.h>

// Primary library under test: full Gluecodium COMMON + Kernel Lime (matches
// Android :LiteKernelCore).
TEST_CASE("LiteKernel hello world") {
  const auto k = litekernel::core::Kernel::make();
  CHECK(k->hello_world() == "Hello from LiteKernel");
}
