#include <doctest/doctest.h>
#include <edgekernel/core/ai/AiSettings.h>
#include <edgekernel/core/ai/litertlm/LiteRtLm.h>
#include <edgekernel/core/runtime/EdgeKernelRuntime.h>
#include <edgekernel/core/runtime/InferenceRuntime.h>
#include <edgekernel/core/runtime/InferenceSession.h>
#include <edgekernel/core/runtime/SessionOptions.h>

#include <memory>

#include "ai/runtime/host/RuntimeHost.h"

namespace ai = ::edgekernel::core::ai;
namespace runtime = ::edgekernel::ai::runtime;
namespace sdk_runtime = ::edgekernel::core::runtime;

// ─────────────────────────────────────────────────────────────────────────────
// C.25-C.27: Factory nullptr contract — no backend registered
//
// When no backend is registered the factories MUST return nullptr.
// ─────────────────────────────────────────────────────────────────────────────

#ifdef EDGEKERNEL_WITH_LITERTLM
TEST_SUITE("ConnectorFactory — nullptr contract (no backend)") {
  struct NoBackendGuard {
    NoBackendGuard() {
      // Reset host with no backend.
      runtime::RuntimeHost::instance().resetForTest();
    }
    ~NoBackendGuard() { runtime::RuntimeHost::instance().initialize(); }
  };

  TEST_CASE(
      "C.25: ChatCompletion factory returns nullptr when no backend "
      "registered") {
    NoBackendGuard guard;

    auto runtime_sdk = sdk_runtime::EdgeKernelRuntime::get_runtime();
    auto session = runtime_sdk->create_session("model.tflite",
                                               sdk_runtime::SessionOptions());

    ai::AiSettings settings;
    auto connector =
        ai::litertlm::LiteRtLm::make_chat_completion(session, settings);
    REQUIRE(connector == nullptr);
  }

  TEST_CASE(
      "C.26: TextGeneration factory returns nullptr when no backend "
      "registered") {
    NoBackendGuard guard;
    auto runtime_sdk = sdk_runtime::EdgeKernelRuntime::get_runtime();
    auto session = runtime_sdk->create_session("model.tflite",
                                               sdk_runtime::SessionOptions());

    ai::AiSettings settings;
    auto connector =
        ai::litertlm::LiteRtLm::make_text_generation(session, settings);
    REQUIRE(connector == nullptr);
  }

  TEST_CASE(
      "C.27: Embedding factory returns nullptr when no backend registered") {
    NoBackendGuard guard;
    auto runtime_sdk = sdk_runtime::EdgeKernelRuntime::get_runtime();
    auto session = runtime_sdk->create_session("model.tflite",
                                               sdk_runtime::SessionOptions());

    ai::AiSettings settings;
    auto connector = ai::litertlm::LiteRtLm::make_embedding(session, settings);
    REQUIRE(connector == nullptr);
  }
}
#endif
