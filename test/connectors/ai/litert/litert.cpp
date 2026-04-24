#include <cortexkernel/connectors/ai/litert/LiteRTConnector.h>
#include <doctest/doctest.h>

#include <string>

// CortexKernelAILiteRT (MAIN_ONLY + links CortexKernelCore). See kernel.cpp
// for Kernel-only tests.
TEST_CASE("CortexKernelAILiteRT hello world") {
  const auto c = cortexkernel::connectors::ai::litert::LiteRTConnector::make();
  CHECK(c->hello_world() == "Hello from CortexKernelAILiteRT");
}
