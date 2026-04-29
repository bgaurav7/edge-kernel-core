#include <doctest/doctest.h>

#include "LiteRtChatCompletion.h"
#include "LiteRtEmbedding.h"
#include "LiteRtTextGeneration.h"

#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtSettings.h>

#include <cmath>
#include <cstdlib>
#include <string>

namespace lime_ai = com::cortexswarm::cortexkernel::ai::litertlm;
namespace lime_core = com::cortexswarm::cortexkernel::core;

// ─────────────────────────────────────────────────────────────────────────────
// Offline tests — LiteRtEmbedding only.
// ChatCompletion and TextGeneration always construct a real LiteRtEngine (which
// opens the model file), so they cannot be tested without a valid model path.
// LiteRtEmbedding uses a stub EmbeddingSession and is safe to construct offline.
// ─────────────────────────────────────────────────────────────────────────────

TEST_CASE("LiteRtFactories — Embedding model_id preserved offline") {
  lime_ai::LiteRtSettings settings;
  settings.model_path = "/tmp/fake.task";
  settings.accelerator = lime_ai::LiteRtAccelerator::CPU;

  auto emb = lime_ai::LiteRtEmbedding::make("embed-v1", settings);
  CHECK(emb->fetch_model_id() == "embed-v1");
}

TEST_CASE("LiteRtFactories — Embedding stub returns empty without real model") {
  lime_ai::LiteRtSettings settings;
  settings.model_path = "/tmp/fake.task";
  auto emb = lime_ai::LiteRtEmbedding::make("stub", settings);
  // LiteRtEmbeddingSession is a known stub; runInference always returns {}.
  CHECK(emb->generate_embedding("hello").empty());
}

// ─────────────────────────────────────────────────────────────────────────────
// Runtime tests — require $LITERT_MODEL_PATH and a full CK_WITH_LITERTLM build.
// ─────────────────────────────────────────────────────────────────────────────

#ifdef CK_WITH_LITERTLM

#ifdef CK_WITH_LITERTLM
TEST_CASE("LiteRtEngine lifecycle") {
  const char* modelPath = std::getenv("LITERT_MODEL_PATH");
  if (modelPath == nullptr) {
    MESSAGE("LITERT_MODEL_PATH unset — skipping engine lifecycle tests");
    return;
  }

  cortexkernel::litertlm::EngineConfig cfg;
  cfg.modelPath = modelPath;
  cfg.accelerator = lime_ai::LiteRtAccelerator::CPU;
  cfg.allowFallback = true;

  SUBCASE("init and teardown do not crash") {
    cortexkernel::litertlm::LiteRtEngine engine(cfg);
    auto lease = engine.acquireLease();
    REQUIRE(lease.ok());
    CHECK(lease->valid());
  }

  SUBCASE("CPU backend is not GPU") {
    cortexkernel::litertlm::LiteRtEngine engine(cfg);
    CHECK(engine.config().accelerator == lime_ai::LiteRtAccelerator::CPU);
  }

  SUBCASE("shared_ptr double-release is safe") {
    auto e1 = std::make_shared<cortexkernel::litertlm::LiteRtEngine>(cfg);
    auto e2 = e1;
    e1.reset();
    CHECK(e2.use_count() == 1);
    e2.reset();
  }
}
#endif  // CK_WITH_LITERTLM

TEST_CASE("LiteRtFactories — model_id preserved through Lime constructor") {
  const char* modelPath = std::getenv("LITERT_MODEL_PATH");
  if (modelPath == nullptr) {
    MESSAGE("LITERT_MODEL_PATH unset — skipping factory mapping tests");
    return;
  }

  lime_ai::LiteRtSettings settings;
  settings.model_path = modelPath;
  settings.accelerator = lime_ai::LiteRtAccelerator::CPU;
  settings.allow_fallback = false;

  SUBCASE("ChatCompletion") {
    auto cc = lime_ai::LiteRtChatCompletion::make("gemma-2b-it", settings);
    CHECK(cc->fetch_model_id() == "gemma-2b-it");
  }

  SUBCASE("TextGeneration") {
    auto tg = lime_ai::LiteRtTextGeneration::make("gemma-2b-it", settings);
    CHECK(tg->fetch_model_id() == "gemma-2b-it");
  }
}

TEST_CASE("LiteRtFactories — ChatCompletion attributes reflect EngineConfig fields") {
  const char* modelPath = std::getenv("LITERT_MODEL_PATH");
  if (modelPath == nullptr) {
    MESSAGE("LITERT_MODEL_PATH unset — skipping attributes test");
    return;
  }

  lime_ai::LiteRtSettings settings;
  settings.model_path = modelPath;
  settings.enable_vision = false;

  auto cc = lime_ai::LiteRtChatCompletion::make("test", settings);
  const auto attrs = cc->fetch_attributes();
  const auto it = attrs.find("supports_vision");
  REQUIRE(it != attrs.end());
  CHECK(it->second == "false");
}

TEST_CASE("LiteRtChatCompletion single-turn completion") {
  const char* modelPath = std::getenv("LITERT_MODEL_PATH");
  if (modelPath == nullptr) {
    MESSAGE("LITERT_MODEL_PATH unset — skipping completion tests");
    return;
  }

  lime_ai::LiteRtSettings settings;
  settings.model_path = modelPath;
  settings.accelerator = lime_ai::LiteRtAccelerator::CPU;
  auto cc = lime_ai::LiteRtChatCompletion::make("gemma-4-E2B-it", settings);

  lime_core::ChatMessage userMsg;
  userMsg.role = lime_core::ChatRole::USER;
  lime_core::ContentPart part;
  part.type = lime_core::ContentPartType::TEXT;
  part.text = "Hello";
  userMsg.parts = {part};

  lime_core::ExecutionSettings execSettings;
  const auto result = cc->run_completion({userMsg}, execSettings);
  CHECK_FALSE(result.text.empty());
}

TEST_CASE("LiteRtEmbedding — dimension and norm") {
  const char* modelPath = std::getenv("LITERT_MODEL_PATH");
  if (modelPath == nullptr) {
    MESSAGE("LITERT_MODEL_PATH unset — skipping embedding tests");
    return;
  }

  lime_ai::LiteRtSettings settings;
  settings.model_path = modelPath;
  settings.normalize_embeddings = true;
  settings.accelerator = lime_ai::LiteRtAccelerator::CPU;
  auto emb = lime_ai::LiteRtEmbedding::make("gemma-4-E2B-it", settings);

  SUBCASE("output is non-empty") {
    CHECK_FALSE(emb->generate_embedding("Hello").empty());
  }

  SUBCASE("normalized output has unit norm") {
    const auto out = emb->generate_embedding("Hello");
    if (out.empty()) {
      MESSAGE("empty embedding — skipping norm check");
      return;
    }
    float sq = 0.0f;
    for (float x : out) sq += x * x;
    CHECK(std::fabs(std::sqrt(sq) - 1.0f) < 0.2f);
  }
}

#endif  // CK_WITH_LITERTLM
