#include <doctest/doctest.h>
#include <memory>
#include <cortexkernel/core/ai/litertlm/LiteRtLm.h>
#include <cortexkernel/core/ai/AiSettings.h>
#include <cortexkernel/core/runtime/CortexKernelRuntime.h>
#include <cortexkernel/core/runtime/InferenceRuntime.h>
#include <cortexkernel/core/runtime/InferenceSession.h>
#include <cortexkernel/core/runtime/SessionOptions.h>

#include "ai/runtime/host/RuntimeHost.h"

namespace ai = ::cortexkernel::core::ai;
namespace runtime = ::cortexkernel::ai::runtime;
namespace sdk_runtime = ::cortexkernel::core::runtime;

// ─────────────────────────────────────────────────────────────────────────────
// C.25-C.27: Factory nullptr contract — no backend registered
//
// When no backend is registered the factories MUST return nullptr.
// ─────────────────────────────────────────────────────────────────────────────

TEST_SUITE("ConnectorFactory — nullptr contract (no backend)") {

  struct NoBackendGuard {
    NoBackendGuard() {
      // Reset host with no backend.
      runtime::RuntimeHost::instance().resetForTest();
    }
    ~NoBackendGuard() {
      runtime::RuntimeHost::instance().initialize();
    }
  };

#ifdef CK_WITH_LITERTLM
  TEST_CASE("C.25: ChatCompletion factory returns nullptr when no backend registered") {
    NoBackendGuard guard;

    auto runtime_sdk = sdk_runtime::CortexKernelRuntime::get_runtime();
    auto session = runtime_sdk->create_session(
        "model.tflite", sdk_runtime::SessionOptions());

    ai::AiSettings settings;
    auto connector = ai::litertlm::LiteRtLm::make_chat_completion(session, settings);
    REQUIRE(connector == nullptr);
  }

  TEST_CASE("C.26: TextGeneration factory returns nullptr when no backend registered") {
    NoBackendGuard guard;
    auto runtime_sdk = sdk_runtime::CortexKernelRuntime::get_runtime();
    auto session = runtime_sdk->create_session(
        "model.tflite", sdk_runtime::SessionOptions());

    ai::AiSettings settings;
    auto connector = ai::litertlm::LiteRtLm::make_text_generation(session, settings);
    REQUIRE(connector == nullptr);
  }

  TEST_CASE("C.27: Embedding factory returns nullptr when no backend registered") {
    NoBackendGuard guard;
    auto runtime_sdk = sdk_runtime::CortexKernelRuntime::get_runtime();
    auto session = runtime_sdk->create_session(
        "model.tflite", sdk_runtime::SessionOptions());

    ai::AiSettings settings;
    auto connector = ai::litertlm::LiteRtLm::make_embedding(session, settings);
    REQUIRE(connector == nullptr);
  }
#endif
}
