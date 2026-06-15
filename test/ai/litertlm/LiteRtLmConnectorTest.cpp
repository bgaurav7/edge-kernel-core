// LiteRtLm engine lifecycle tests.
// Uses internal ::cortexkernel::litertlm API — cannot be expressed via public
// Gluecodium API. All factory, model-id, attributes, embedding, and single-turn
// tests have been migrated to test/core/ai/ConnectorFactoryTest.cpp.

#include <doctest/doctest.h>

#include "testutil/ModelGuard.h"

#include <cortexkernel/core/ai/AiSettings.h>
#include <cortexkernel/core/ai/ChatCompletionConnector.h>
#include <cortexkernel/core/ai/litertlm/LiteRtLm.h>

#include <memory>
#include <string>

#include "LiteRtLmEngine.h"
#include "testutil/LiteRtLmTestEngine.h"

namespace ai = ::cortexkernel::core::ai;
namespace litertlm = ::cortexkernel::litertlm;

// ─────────────────────────────────────────────────────────────────────────────
// Runtime tests — require $LITERT_MODEL_PATH and a full CK_WITH_LITERTLM build.
// ─────────────────────────────────────────────────────────────────────────────

TEST_CASE("LiteRtLmEngine lifecycle") {
  SKIP_IF_NO_MODEL();
  const char* modelPath = getLiteRtModelPath();

  litertlm::EngineConfig cfg;
  cfg.modelPath = modelPath;
  cfg.accelerator = ai::AiAccelerator::CPU;
  cfg.allowFallback = true;

  SUBCASE("init and teardown do not crash") {
    auto engine = litertlm::testutil::loadTestEngine(cfg);
    REQUIRE(engine != nullptr);
  }

  SUBCASE("CPU backend is not GPU") {
    auto engine = litertlm::testutil::loadTestEngine(cfg);
    REQUIRE(engine != nullptr);
    CHECK(engine->config().accelerator == ai::AiAccelerator::CPU);
  }

  SUBCASE("shared_ptr double-release is safe") {
    auto e1 = litertlm::testutil::loadTestEngine(cfg);
    REQUIRE(e1 != nullptr);
    auto e2 = e1;
    e1.reset();
    CHECK(e2.use_count() == 1);
    e2.reset();
  }
}

TEST_CASE("LiteRtLmChatCompletion.cancel() when idle — no crash") {
  // Reason: cancel() on a connector with no active stream must be a no-op.
  // Does not require a real model — the session has no active_context_
  // weak_ptr.
  SKIP_IF_NO_MODEL();
  const char* modelPath = getLiteRtModelPath();

  ai::AiSettings settings;
  settings.model_path = modelPath;
  settings.accelerator = ai::AiAccelerator::CPU;
  settings.allow_fallback = true;

  auto connector = ai::litertlm::LiteRtLm::make_chat_completion("test", settings);
  REQUIRE(connector != nullptr);

  // Must not crash or assert.
  connector->cancel();
  connector->cancel();  // double cancel also safe
}
