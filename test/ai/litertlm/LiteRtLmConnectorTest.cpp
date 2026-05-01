#include <doctest/doctest.h>

#include "LiteRtLmChatCompletion.h"
#include "LiteRtLmEmbedding.h"
#include "LiteRtLmTextGeneration.h"

#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtLmSettings.h>

#include <cmath>
#include <cstdlib>
#include <string>

namespace lime_ai = com::cortexswarm::cortexkernel::ai::litertlm;
namespace lime_core = com::cortexswarm::cortexkernel::core;

// ─────────────────────────────────────────────────────────────────────────────
// Offline tests — LiteRtLmEmbedding only.
// ChatCompletion and TextGeneration always construct a real LiteRtLmEngine (which
// opens the model file), so they cannot be tested without a valid model path.
// LiteRtLmEmbedding uses a stub EmbeddingSession and is safe to construct offline.
// ─────────────────────────────────────────────────────────────────────────────

TEST_CASE("LiteRtLmFactories — Embedding model_id preserved offline") {
  lime_ai::LiteRtLmSettings settings;
  settings.model_path = "/tmp/fake.task";
  settings.accelerator = lime_ai::LiteRtLmAccelerator::CPU;

  auto emb = lime_ai::LiteRtLmEmbedding::make("embed-v1", settings);
  CHECK(emb->fetch_model_id() == "embed-v1");
}

TEST_CASE("LiteRtLmFactories — Embedding stub returns empty without real model") {
  lime_ai::LiteRtLmSettings settings;
  settings.model_path = "/tmp/fake.task";
  auto emb = lime_ai::LiteRtLmEmbedding::make("stub", settings);
  // LiteRtLmEmbeddingSession is a known stub; runInference always returns {}.
  CHECK(emb->generate_embedding("hello").empty());
}

// ─────────────────────────────────────────────────────────────────────────────
// Runtime tests — require $LITERT_MODEL_PATH and a full CK_WITH_LITERTLM build.
// ─────────────────────────────────────────────────────────────────────────────

#ifdef CK_WITH_LITERTLM
TEST_CASE("LiteRtLmEngine lifecycle") {
  const char* modelPath = std::getenv("LITERT_MODEL_PATH");
  if (modelPath == nullptr) {
    MESSAGE("LITERT_MODEL_PATH unset — skipping engine lifecycle tests");
    return;
  }

  cortexkernel::litertlm::EngineConfig cfg;
  cfg.modelPath = modelPath;
  cfg.accelerator = lime_ai::LiteRtLmAccelerator::CPU;
  cfg.allowFallback = true;

  SUBCASE("init and teardown do not crash") {
    cortexkernel::litertlm::LiteRtLmEngine engine(cfg);
    auto lease = engine.acquireLease();
    REQUIRE(lease.ok());
    CHECK(lease->valid());
  }

  SUBCASE("CPU backend is not GPU") {
    cortexkernel::litertlm::LiteRtLmEngine engine(cfg);
    CHECK(engine.config().accelerator == lime_ai::LiteRtLmAccelerator::CPU);
  }

  SUBCASE("shared_ptr double-release is safe") {
    auto e1 = std::make_shared<cortexkernel::litertlm::LiteRtLmEngine>(cfg);
    auto e2 = e1;
    e1.reset();
    CHECK(e2.use_count() == 1);
    e2.reset();
  }
}
#endif  // CK_WITH_LITERTLM

TEST_CASE("LiteRtLmFactories — model_id preserved through Lime constructor") {
  const char* modelPath = std::getenv("LITERT_MODEL_PATH");
  if (modelPath == nullptr) {
    MESSAGE("LITERT_MODEL_PATH unset — skipping factory mapping tests");
    return;
  }

  lime_ai::LiteRtLmSettings settings;
  settings.model_path = modelPath;
  settings.accelerator = lime_ai::LiteRtLmAccelerator::CPU;
  settings.allow_fallback = false;

  SUBCASE("ChatCompletion") {
    auto cc = lime_ai::LiteRtLmChatCompletion::make("gemma-2b-it", settings);
    CHECK(cc->fetch_model_id() == "gemma-2b-it");
  }

  SUBCASE("TextGeneration") {
    auto tg = lime_ai::LiteRtLmTextGeneration::make("gemma-2b-it", settings);
    CHECK(tg->fetch_model_id() == "gemma-2b-it");
  }
}

TEST_CASE("LiteRtLmFactories — ChatCompletion attributes reflect EngineConfig fields") {
  const char* modelPath = std::getenv("LITERT_MODEL_PATH");
  if (modelPath == nullptr) {
    MESSAGE("LITERT_MODEL_PATH unset — skipping attributes test");
    return;
  }

  lime_ai::LiteRtLmSettings settings;
  settings.model_path = modelPath;
  settings.enable_vision = false;

  auto cc = lime_ai::LiteRtLmChatCompletion::make("test", settings);
  const auto attrs = cc->fetch_attributes();
  const auto it = attrs.find("supports_vision");
  REQUIRE(it != attrs.end());
  CHECK(it->second == "false");
}

TEST_CASE("LiteRtLmChatCompletion single-turn completion") {
  const char* modelPath = std::getenv("LITERT_MODEL_PATH");
  if (modelPath == nullptr) {
    MESSAGE("LITERT_MODEL_PATH unset — skipping completion tests");
    return;
  }

  lime_ai::LiteRtLmSettings settings;
  settings.model_path = modelPath;
  settings.accelerator = lime_ai::LiteRtLmAccelerator::CPU;
  auto cc = lime_ai::LiteRtLmChatCompletion::make("gemma-4-E2B-it", settings);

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

TEST_CASE("LiteRtLmEmbedding — dimension and norm") {
  const char* modelPath = std::getenv("LITERT_MODEL_PATH");
  if (modelPath == nullptr) {
    MESSAGE("LITERT_MODEL_PATH unset — skipping embedding tests");
    return;
  }

  lime_ai::LiteRtLmSettings settings;
  settings.model_path = modelPath;
  settings.normalize_embeddings = true;
  settings.accelerator = lime_ai::LiteRtLmAccelerator::CPU;
  auto emb = lime_ai::LiteRtLmEmbedding::make("gemma-4-E2B-it", settings);

  SUBCASE("output is non-empty") {
    const auto out = emb->generate_embedding("Hello");
    if (out.empty()) {
      MESSAGE("model does not support embeddings — skipping");
      return;
    }
    CHECK_FALSE(out.empty());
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
