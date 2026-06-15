#include <doctest/doctest.h>
#include <memory>
#include <cortexkernel/core/Kernel.h>
#include <cortexkernel/core/ai/litertlm/LiteRtLm.h>
#include <cortexkernel/core/ai/AiSettings.h>

#include "ai/runtime/host/RuntimeHost.h"
#include "ai/runtime/orchestration/ModelOrchestrator.h"
#include "ai/runtime/orchestration/BackendCapabilityRegistry.h"
#include "testutil/ModelGuard.h"
#include "ai/runtime/sessions/SessionCoordinator.h"
#include "ai/litertlm/LiteRtLmChatCompletion.h"

namespace runtime = ::cortexkernel::ai::runtime;
namespace core = ::cortexkernel::core;

TEST_SUITE("ai::runtime::BootstrapIntegration") {
  TEST_CASE("Kernel::make sets ProdBackendRegistrationPolicy and connectors get backends") {
    // 1. Start from a clean, initialized state with no backends.
    runtime::RuntimeHost::instance().setRegistrationPolicy(nullptr);
    runtime::RuntimeHost::instance().resetForTest();

    auto adapters = runtime::RuntimeHost::instance().orchestrator().registry().getAllAdapters();
    REQUIRE(adapters.empty());

    // 2. Call Kernel::make(). The runtime is already initialized (resetForTest sets
    //    initialized_=true). setRegistrationPolicy() detects this and applies the
    //    policy immediately — no second initialize() call is needed.
    auto kernel = core::Kernel::make();

#ifdef CK_WITH_LITERTLM
    adapters = runtime::RuntimeHost::instance().orchestrator().registry().getAllAdapters();
    REQUIRE(adapters.size() == 1);
    CHECK(adapters[0]->backendId() == "litertlm");

    // 3. Create a connector and verify the orchestrator attached a backend session.
    SKIP_IF_NO_MODEL();
    core::ai::AiSettings settings;
    settings.model_path = getLiteRtModelPath();

    auto connector = core::ai::litertlm::LiteRtLm::make_chat_completion("test_model", settings);
    REQUIRE(connector != nullptr);

    auto concrete = std::dynamic_pointer_cast<cortexkernel::litertlm::LiteRtLmChatCompletion>(connector);
    REQUIRE(concrete != nullptr);

    auto session_ctx = concrete->session_ctx();
    REQUIRE(session_ctx != nullptr);

    auto logical = session_ctx->logical();
    REQUIRE(logical != nullptr);

    auto backend_session = logical->getBackendSession();
    REQUIRE(backend_session != nullptr);
#else
    adapters = runtime::RuntimeHost::instance().orchestrator().registry().getAllAdapters();
    REQUIRE(adapters.empty());
#endif
  }

  TEST_CASE("Connector created before Kernel::make() returns nullptr; late connector succeeds") {
    // Contract: factory construction is a hard failure — nullptr is returned — when
    // no backend is registered.  This forces callers to check for null rather than
    // silently carrying a "broken" connector that fails only at first inference call.
    //
    // Sequence under test:
    //   (a) resetForTest with no policy → no adapters registered
    //   (b) make_chat_completion → factory returns nullptr (loud failure)
    //   (c) Kernel::make() → setRegistrationPolicy re-applies policy immediately
    //       because the runtime is already initialized_=true
    //   (d) make_chat_completion → factory returns a live connector with backend attached

    // 1. Full clean reset — wipe policy so no adapters auto-register.
    runtime::RuntimeHost::instance().setRegistrationPolicy(nullptr);
    runtime::RuntimeHost::instance().resetForTest();

#ifdef CK_WITH_LITERTLM
    SKIP_IF_NO_MODEL();
    core::ai::AiSettings settings;
    settings.model_path = getLiteRtModelPath();

    // 2. Create a connector with no backend registered.
    //    Expect nullptr — the factory must not return a "broken" connector.
    auto early_connector = core::ai::litertlm::LiteRtLm::make_chat_completion(
        "test_model_early", settings);
    REQUIRE(early_connector == nullptr);  // Hard failure: no backend available.

    // Runtime is initialized but still has no adapters.
    auto adapters = runtime::RuntimeHost::instance().orchestrator().registry().getAllAdapters();
    REQUIRE(adapters.empty());

    // 3. Kernel::make() runs — setRegistrationPolicy() re-applies policy
    //    immediately because the runtime is already initialized.
    auto kernel = core::Kernel::make();

    adapters = runtime::RuntimeHost::instance().orchestrator().registry().getAllAdapters();
    REQUIRE(adapters.size() == 1);
    CHECK(adapters[0]->backendId() == "litertlm");

    // 4. A connector created AFTER late registration must get a live backend session.
    auto late_connector = core::ai::litertlm::LiteRtLm::make_chat_completion(
        "test_model_late", settings);
    REQUIRE(late_connector != nullptr);  // Backend is now registered: must succeed.

    auto concrete = std::dynamic_pointer_cast<cortexkernel::litertlm::LiteRtLmChatCompletion>(
        late_connector);
    REQUIRE(concrete != nullptr);
    REQUIRE(concrete->session_ctx() != nullptr);

    auto logical = concrete->session_ctx()->logical();
    REQUIRE(logical != nullptr);
    REQUIRE(logical->getBackendSession() != nullptr);
#endif
  }
}
