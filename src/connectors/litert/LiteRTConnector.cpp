#include <cortexkernel/connectors/litert/LiteRTConnector.h>

#include <string>

namespace {

// Pipeline placeholder: real LiteRT / CompiledModel integration belongs here.

class LiteRTConnectorImpl final
    : public cortexkernel::connectors::litert::LiteRTConnector {
 public:
  LiteRTConnectorImpl() = default;

  std::string hello_world() override {
    return "Hello from CortexKernelConnectorsLiteRT";
  }
};

}  // namespace

namespace cortexkernel::connectors::litert {

std::shared_ptr<LiteRTConnector> LiteRTConnector::make() {
  return std::make_shared<LiteRTConnectorImpl>();
}

}  // namespace cortexkernel::connectors::litert
