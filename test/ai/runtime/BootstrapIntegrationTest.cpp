#include <doctest/doctest.h>
#include <edgekernel/core/ai/AiSettings.h>
#include <edgekernel/core/ai/litertlm/LiteRtLm.h>
#include <edgekernel/core/runtime/EdgeKernelRuntime.h>
#include <edgekernel/core/runtime/InferenceRuntime.h>
#include <edgekernel/core/runtime/InferenceSession.h>
#include <edgekernel/core/runtime/SessionOptions.h>

#include <memory>

#include "ai/litertlm/LiteRtLmChatCompletion.h"
#include "ai/runtime/host/RuntimeHost.h"
#include "ai/runtime/sessions/SessionCoordinator.h"

#ifdef EDGEKERNEL_WITH_LITERTLM
#include "LiteRtLmBackendAdapter.h"
#endif

namespace runtime = ::edgekernel::ai::runtime;
namespace core = ::edgekernel::core;
namespace sdk_runtime = ::edgekernel::core::runtime;

TEST_SUITE("ai::runtime::BootstrapIntegration") {
  TEST_CASE("Factory auto-registers backend; session and connector are wired") {
    // Start clean.
    runtime::RuntimeHost::instance().resetForTest();

    // Backend is NOT set until a factory function is called.
    CHECK_FALSE(runtime::RuntimeHost::instance().hasBackend());

#ifdef EDGEKERNEL_WITH_LITERTLM
    core::ai::AiSettings settings;
    settings.model_path = "model.tflite";

    // make_chat_completion triggers ensureBackendRegistered() internally.
    // Even without a real model file the factory wires the backend.
    auto connector = core::ai::litertlm::LiteRtLm::make_chat_completion(
        "model.tflite", settings);

    // Backend must now be registered regardless of model existence.
    CHECK(runtime::RuntimeHost::instance().hasBackend());

    if (!connector) {
      // Model not present — backend load failed, but backend is registered.
      MESSAGE("model absent: wiring not checked — skipping");
      return;
    }

    auto concrete =
        std::dynamic_pointer_cast<edgekernel::litertlm::LiteRtLmChatCompletion>(
            connector);
    REQUIRE(concrete != nullptr);

    auto session_ctx = concrete->session_ctx();
    REQUIRE(session_ctx != nullptr);

    auto logical = session_ctx->logical();
    REQUIRE(logical != nullptr);
    CHECK(!logical->id().empty());

    auto backend_session = logical->getBackendSession();
    CHECK(backend_session != nullptr);
#endif
  }

  TEST_CASE("create_session returns valid session ID after bootstrap") {
    runtime::RuntimeHost::instance().resetForTest();

    auto runtime_sdk = sdk_runtime::EdgeKernelRuntime::get_runtime();
    sdk_runtime::SessionOptions options;

#ifdef EDGEKERNEL_WITH_LITERTLM
    // Ensure backend is registered first (factory path).
    runtime::RuntimeHost::instance().setBackend(
        std::make_unique<::edgekernel::litertlm::LiteRtLmBackendAdapter>());
#endif

    auto session = runtime_sdk->create_session("model.tflite", options);
    REQUIRE(session != nullptr);
    CHECK(!session->get_id().empty());
    session->close();
  }
}
