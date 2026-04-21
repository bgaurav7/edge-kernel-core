#include <cortexkernel/connectors/litert/LiteRTConnector.h>
#include <doctest/doctest.h>

#include <string>

// CortexKernelConnectorsLiteRT (MAIN_ONLY + links CortexKernel). See kernel.cpp
// for Kernel-only tests.
TEST_CASE("CortexKernelConnectorsLiteRT hello world") {
  using namespace cortexkernel::connectors::litert;
  const auto c = LiteRTConnector::make();
  CHECK(c->hello_world() == "Hello from CortexKernelConnectorsLiteRT");
}
