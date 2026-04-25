#include <cortexkernel/ai/litert/LiteRtChatCompletion.h>

#include <string>

namespace {

// Pipeline placeholder: real LiteRT / CompiledModel integration belongs here.

class LiteRtChatCompletionImpl final
    : public cortexkernel::ai::litert::LiteRtChatCompletion {
 public:
  LiteRtChatCompletionImpl() = default;

  std::string hello_world() override {
    return "Hello from CortexKernelAiLiteRt";
  }
};

}  // namespace

namespace cortexkernel::ai::litert {

std::shared_ptr<LiteRtChatCompletion> LiteRtChatCompletion::make() {
  return std::make_shared<LiteRtChatCompletionImpl>();
}

}  // namespace cortexkernel::ai::litert
