#include <doctest/doctest.h>
#include <memory>
#include <litekernel/core/ai/litertlm/LiteRtLm.h>
#include <litekernel/core/ai/AiSettings.h>
#include <litekernel/core/runtime/LiteKernelRuntime.h>
#include <litekernel/core/runtime/InferenceRuntime.h>
#include <litekernel/core/runtime/InferenceSession.h>
#include <litekernel/core/runtime/SessionOptions.h>

#include "ai/runtime/host/RuntimeHost.h"

namespace ai = ::litekernel::core::ai;
namespace runtime = ::litekernel::ai::runtime;
namespace sdk_runtime = ::litekernel::core::runtime;

// ─────────────────────────────────────────────────────────────────────────────
// C.25-C.27: Factory nullptr contract — no backend registered
//
// When no backend is registered the factories MUST return nullptr.
// ─────────────────────────────────────────────────────────────────────────────

#ifdef LITEKERNEL_WITH_LITERTLM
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

  TEST_CASE("C.25: ChatCompletion factory returns nullptr when no backend registered") {
    NoBackendGuard guard;

    auto runtime_sdk = sdk_runtime::LiteKernelRuntime::get_runtime();
    auto session = runtime_sdk->create_session(
        "model.tflite", sdk_runtime::SessionOptions());

    ai::AiSettings settings;
    auto connector = ai::litertlm::LiteRtLm::make_chat_completion(session, settings);
    REQUIRE(connector == nullptr);
  }

  TEST_CASE("C.26: TextGeneration factory returns nullptr when no backend registered") {
    NoBackendGuard guard;
    auto runtime_sdk = sdk_runtime::LiteKernelRuntime::get_runtime();
    auto session = runtime_sdk->create_session(
        "model.tflite", sdk_runtime::SessionOptions());

    ai::AiSettings settings;
    auto connector = ai::litertlm::LiteRtLm::make_text_generation(session, settings);
    REQUIRE(connector == nullptr);
  }

  TEST_CASE("C.27: Embedding factory returns nullptr when no backend registered") {
    NoBackendGuard guard;
    auto runtime_sdk = sdk_runtime::LiteKernelRuntime::get_runtime();
    auto session = runtime_sdk->create_session(
        "model.tflite", sdk_runtime::SessionOptions());

    ai::AiSettings settings;
    auto connector = ai::litertlm::LiteRtLm::make_embedding(session, settings);
    REQUIRE(connector == nullptr);
  }
}
#endif
