#define DOCTEST_CONFIG_IMPLEMENT
#include <doctest/doctest.h>

#include "ai/runtime/host/RuntimeHost.h"
#include "ai/runtime/orchestration/BackendCapabilityRegistry.h"
#include "ai/runtime/orchestration/ModelOrchestrator.h"

#ifdef CK_WITH_LITERTLM
#include "ai/litertlm/LiteRtLmBackendAdapter.h"
#endif

#include "ai/llamacpp/LlamaCppBackendAdapter.h"

namespace {
class TestBackendRegistrationPolicy : public cortexkernel::ai::runtime::IBackendRegistrationPolicy {
 public:
  void registerBackends(cortexkernel::ai::runtime::BackendCapabilityRegistry& registry) override {
#ifdef CK_WITH_LITERTLM
    registry.registerAdapter(std::make_shared<::cortexkernel::litertlm::LiteRtLmBackendAdapter>());
#endif
    registry.registerAdapter(std::make_shared<::cortexkernel::ai::llamacpp::LlamaCppBackendAdapter>());
  }
};
}

int main(int argc, char** argv) {
    doctest::Context context;
    context.applyCommandLine(argc, argv);

    cortexkernel::ai::runtime::RuntimeHost::instance().setRegistrationPolicy(
        std::make_unique<TestBackendRegistrationPolicy>());
    cortexkernel::ai::runtime::RuntimeHost::instance().initialize();

    int res = context.run();

    if (context.shouldExit()) {
        return res;
    }

    return res;
}
