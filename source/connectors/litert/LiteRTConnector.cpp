#include <cortexkernel/connectors/litert/LiteRTConnector.h>

#include <string>
#include <utility>

namespace {

class LiteRTConnectorImpl final : public cortexkernel::connectors::litert::LiteRTConnector {
public:
  LiteRTConnectorImpl() = default;

  std::string hello_world() override {
    return std::string("Hello from CortexKernelConnectorsLiteRT");
  }
};

} // namespace

namespace cortexkernel::connectors::litert {

std::shared_ptr<LiteRTConnector> LiteRTConnector::make() {
  return std::make_shared<LiteRTConnectorImpl>();
}

} // namespace cortexkernel::connectors::litert
