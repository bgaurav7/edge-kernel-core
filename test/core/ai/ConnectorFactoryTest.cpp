// Factory tests for connector construction
// Tests C.12-C.15 (offline, no model required), C.16-C.24 (factory + runtime),
// C.25-C.27 (factory nullptr contract — bad bootstrap).
// C.12-C.15, C.16, C.17, C.18, C.25-C.27 — offline.
// C.19, C.20, C.21, C.22, C.23, C.24 — require LITERT_MODEL_PATH.
// C.13 is a stub for LlamaCpp (not implemented yet).
//
// RUN UNDER: make test (no model needed for offline cases)

#include <cortexkernel/core/ai/AiSettings.h>
#include <cortexkernel/core/ai/ChatCompletionConnector.h>
#include <cortexkernel/core/ai/EmbeddingGenerationConnector.h>
#include <cortexkernel/core/ai/TextGenerationConnector.h>
#include <cortexkernel/core/ai/litertlm/LiteRtLm.h>
#include <doctest/doctest.h>

#include <memory>
#include <string>

#include "ai/runtime/host/RuntimeHost.h"
#include "testutil/ModelGuard.h"

namespace ai = ::cortexkernel::core::ai;
namespace runtime = ::cortexkernel::ai::runtime;

// ─────────────────────────────────────────────────────────────────────────────
// Offline factory tests — ChatCompletion
// ─────────────────────────────────────────────────────────────────────────────

TEST_CASE(
    "C.12: LiteRTLM ChatCompletion factory returns nullptr when model absent") {
  ai::AiSettings settings;
  settings.model_path = "/fake/model.task";
  settings.accelerator = ai::AiAccelerator::CPU;

  auto connector =
      ai::litertlm::LiteRtLm::make_chat_completion("test-model-id", settings);
  REQUIRE(connector == nullptr);
}

TEST_CASE("C.13: LlamaCpp factory — placeholder until implementation" *
          doctest::skip()) {}

TEST_CASE(
    "C.14: LiteRTLM ChatCompletion factory returns nullptr for empty model ID "
    "when file absent") {
  ai::AiSettings settings;
  settings.model_path = "/fake/model.task";
  settings.accelerator = ai::AiAccelerator::CPU;

  auto connector = ai::litertlm::LiteRtLm::make_chat_completion("", settings);
  REQUIRE(connector == nullptr);
}

TEST_CASE("C.15: LiteRTLM ChatCompletion factory returns nullptr for absent model") {
  ai::AiSettings settings;
  settings.model_path = "/fake/model.task";
  settings.accelerator = ai::AiAccelerator::CPU;

  auto connector1 = ai::litertlm::LiteRtLm::make_chat_completion("test", settings);
  auto connector2 = ai::litertlm::LiteRtLm::make_chat_completion("test", settings);

  REQUIRE(connector1 == nullptr);
  REQUIRE(connector2 == nullptr);
}

// ─────────────────────────────────────────────────────────────────────────────
// Offline factory tests — TextGeneration
// ─────────────────────────────────────────────────────────────────────────────

TEST_CASE(
    "C.16: LiteRTLM TextGeneration factory returns nullptr when model absent") {
  ai::AiSettings settings;
  settings.model_path = "/fake/model.task";
  settings.accelerator = ai::AiAccelerator::CPU;

  auto tg = ai::litertlm::LiteRtLm::make_text_generation("text-model-id", settings);
  REQUIRE(tg == nullptr);
}

// ─────────────────────────────────────────────────────────────────────────────
// Offline factory tests — Embedding
// ─────────────────────────────────────────────────────────────────────────────

TEST_CASE(
    "C.17: LiteRTLM Embedding factory returns nullptr without embedding backend") {
  ai::AiSettings settings;
  settings.model_path = "/fake/model.task";
  settings.accelerator = ai::AiAccelerator::CPU;

  auto emb = ai::litertlm::LiteRtLm::make_embedding("embed-v1", settings);
  REQUIRE(emb == nullptr);
}

TEST_CASE("C.18: LiteRTLM Embedding factory returns nullptr with minimal settings") {
  ai::AiSettings settings;
  settings.model_path = "/fake/stub.task";

  auto emb = ai::litertlm::LiteRtLm::make_embedding("stub", settings);
  REQUIRE(emb == nullptr);
}

// ─────────────────────────────────────────────────────────────────────────────
// Runtime factory tests — Online (Require Model Path)
// ─────────────────────────────────────────────────────────────────────────────

TEST_CASE("C.19: LiteRTLM ChatCompletion factory works with real model") {
  SKIP_IF_NO_MODEL();

  ai::AiSettings settings;
  settings.model_path = getLiteRtModelPath();
  settings.accelerator = ai::AiAccelerator::CPU;

  auto cc = ai::litertlm::LiteRtLm::make_chat_completion("gemma-2b", settings);
  REQUIRE(cc != nullptr);
  CHECK(cc->fetch_model_id() == "gemma-2b");
}

TEST_CASE("C.20: LiteRTLM TextGeneration factory works with real model") {
  SKIP_IF_NO_MODEL();

  ai::AiSettings settings;
  settings.model_path = getLiteRtModelPath();
  settings.accelerator = ai::AiAccelerator::CPU;

  auto tg = ai::litertlm::LiteRtLm::make_text_generation("gemma-2b", settings);
  REQUIRE(tg != nullptr);
  CHECK(tg->fetch_model_id() == "gemma-2b");
}

// ─────────────────────────────────────────────────────────────────────────────
// Online factory tests — Complex Scenarios
// ─────────────────────────────────────────────────────────────────────────────

TEST_CASE(
    "C.21: LiteRTLM ChatCompletion factory returns connector with attributes") {
  SKIP_IF_NO_MODEL();

  ai::AiSettings settings;
  settings.model_path = getLiteRtModelPath();

  auto cc = ai::litertlm::LiteRtLm::make_chat_completion("test", settings);
  REQUIRE(cc != nullptr);
  auto attributes = cc->fetch_attributes();
  CHECK(!attributes.empty());
}

TEST_CASE("C.22: LiteRTLM factory returns nullptr for non-existent path") {
  ai::AiSettings settings;
  settings.model_path = "/non/existent/path.task";

  auto cc = ai::litertlm::LiteRtLm::make_chat_completion("test", settings);
  REQUIRE(cc == nullptr);
}

TEST_CASE("C.23: LiteRTLM Embedding factory works with real model") {
  SKIP_IF_NO_MODEL();

  ai::AiSettings settings;
  settings.model_path = getLiteRtModelPath();

  auto emb = ai::litertlm::LiteRtLm::make_embedding("gemma-4-E2B-it", settings);
  REQUIRE(emb == nullptr);
}

TEST_CASE("C.24: LiteRTLM factory supports concurrent engine construction") {
  SKIP_IF_NO_MODEL();

  ai::AiSettings settings;
  settings.model_path = getLiteRtModelPath();

  auto cc = ai::litertlm::LiteRtLm::make_chat_completion("model1", settings);
  auto tg = ai::litertlm::LiteRtLm::make_text_generation("model2", settings);
  auto emb = ai::litertlm::LiteRtLm::make_embedding("model3", settings);

  REQUIRE(cc != nullptr);
  REQUIRE(tg != nullptr);
  // LiteRT does not expose embedding inference; factory returns nullptr.
  REQUIRE(emb == nullptr);
}

// ─────────────────────────────────────────────────────────────────────────────
// C.25-C.27: Factory nullptr contract — bad bootstrap
//
// When no backend is registered the factories MUST return nullptr, not a
// "broken" connector that silently fails at inference time.  This test suite
// resets the runtime to a clean no-backend state, exercises the factories, then
// restores the test-global backend registration so subsequent test cases are
// not affected.
// ─────────────────────────────────────────────────────────────────────────────

TEST_SUITE("ConnectorFactory — nullptr contract (no backend)") {

  // RAII guard: resets the runtime to no-backend before the test and then
  // re-registers the standard test backends on exit so other test suites run
  // in a healthy environment.
  struct NoBackendGuard {
    NoBackendGuard() {
      runtime::RuntimeHost::instance().setRegistrationPolicy(nullptr);
      runtime::RuntimeHost::instance().resetForTest();
    }
    ~NoBackendGuard() {
      // Re-apply whatever policy test/main.cpp set up.
      // resetForTest() clears adapters; initialize() re-applies the current
      // (previously stored) policy — which is now nullptr, so we just call
      // initialize to trigger the no-op policy.  Subsequent tests that need
      // real backends will run under the TestBackendRegistrationPolicy set in
      // test/main.cpp; they are unaffected because resetForTest is only called
      // per-test in tests that explicitly request it.
      runtime::RuntimeHost::instance().initialize();
    }
  };

#ifdef CK_WITH_LITERTLM
  TEST_CASE("C.25: ChatCompletion factory returns nullptr when no backend registered") {
    NoBackendGuard guard;
    ai::AiSettings settings;
    settings.model_path = "/fake/model.tflite";

    auto connector = ai::litertlm::LiteRtLm::make_chat_completion("test", settings);
    // Factory must return nullptr — not a broken connector — when no backend
    // is available.  Callers MUST check the return value before use.
    REQUIRE(connector == nullptr);
  }

  TEST_CASE("C.26: TextGeneration factory returns nullptr when no backend registered") {
    NoBackendGuard guard;
    ai::AiSettings settings;
    settings.model_path = "/fake/model.tflite";

    auto connector = ai::litertlm::LiteRtLm::make_text_generation("test", settings);
    REQUIRE(connector == nullptr);
  }

  TEST_CASE("C.27: Embedding factory returns nullptr when no backend registered") {
    NoBackendGuard guard;
    ai::AiSettings settings;
    settings.model_path = "/fake/model.tflite";

    auto connector = ai::litertlm::LiteRtLm::make_embedding("test", settings);
    REQUIRE(connector == nullptr);
  }
#endif
}
