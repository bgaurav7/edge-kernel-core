#include <cortexkernel/ai/litert/LiteRtChatCompletion.h>
#include <doctest/doctest.h>

#include <string>

// CortexKernelAiLiteRt (MAIN_ONLY + links CortexKernelCore). See kernel.cpp
// for Kernel-only tests.
TEST_CASE("CortexKernelAiLiteRt hello world") {
  const auto c = cortexkernel::ai::litert::LiteRtChatCompletion::make();
  CHECK(c->hello_world() == "Hello from CortexKernelAiLiteRt");
}
