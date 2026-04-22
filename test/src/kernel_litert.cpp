#include <cortexkernel/connectors/litert/LiteRTConnector.h>
#include <doctest/doctest.h>

#include <string>

// CortexKernelConnectorsLiteRT (MAIN_ONLY + links CortexKernel). See kernel.cpp
// for Kernel-only tests.
TEST_CASE("CortexKernelConnectorsLiteRT hello world") {
  const auto c = cortexkernel::connectors::litert::LiteRTConnector::make();
  CHECK(c->hello_world() == "Hello from CortexKernelConnectorsLiteRT");
}
