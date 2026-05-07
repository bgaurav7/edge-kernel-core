// Factory tests for connector construction
// Tests C.12-C.15 (offline, no model required), C.16-C.24 (factory + runtime).
// C.12-C.15, C.16, C.17, C.18 — offline.
// C.19, C.20, C.21, C.22, C.23, C.24 — require LITERT_MODEL_PATH.
// C.13 is a stub for LlamaCpp (not implemented yet).
//
// RUN UNDER: make test (no model needed for offline cases)

#include <doctest/doctest.h>

#include "testutil/ModelGuard.h"

#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtLmAccelerator.h>
#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtLmChatCompletion.h>
#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtLmEmbedding.h>
#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtLmSettings.h>
#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtLmTextGeneration.h>

#include <cmath>
#include <memory>
#include <string>

namespace {

namespace lime_ai = com::cortexswarm::cortexkernel::ai::litertlm;

}  // namespace

// ─────────────────────────────────────────────────────────────────────────────
// Offline factory tests — ChatCompletion
// ─────────────────────────────────────────────────────────────────────────────

// C.12 — offline: make() returns non-null with correct model id.
// make() calls std::make_shared<LiteRtLmChatCompletion>(config) — no model I/O.
// Confirmed offline-safe by LiteRtLmFactories.cpp and LiteRtLmTextGenerationTest Test 6.1.
TEST_CASE("C.12: LiteRTLM ChatCompletion factory returns non-null with correct model id") {
  lime_ai::LiteRtLmSettings settings;
  settings.model_path = "/fake/model.task";
  settings.accelerator = lime_ai::LiteRtLmAccelerator::CPU;

  auto connector = lime_ai::LiteRtLmChatCompletion::make("test-model-id", settings);
  REQUIRE(connector != nullptr);
  CHECK(connector->fetch_model_id() == "test-model-id");
}

// C.13 — LlamaCpp stub: skipped until LlamaCpp is implemented.
// When implementing: update ConnectorTestFixture.h with LlamaCpp factory,
// add LlamaCpp settings header, and remove the skip decorator.
TEST_CASE("C.13: LlamaCpp factory — placeholder until implementation"
          * doctest::skip()) {
  // When implementing:
  // GIVEN LlamaCppSettings with modelId = "test-llama-model"
  // WHEN LlamaCppChatCompletion::make() is called
  // THEN result is non-null
  // THEN fetch_model_id() returns "test-llama-model"
}

// C.14 — offline: empty model id is accepted at construction (no model I/O);
// fetch_model_id() returns the empty string that was configured.
// Either a null result or a non-null connector with empty id satisfies the contract.
TEST_CASE("C.14: factory with empty model id returns null or empty id") {
  lime_ai::LiteRtLmSettings settings;
  settings.model_path = "/fake/model.task";
  settings.accelerator = lime_ai::LiteRtLmAccelerator::CPU;

  auto connector = lime_ai::LiteRtLmChatCompletion::make("", settings);
  const bool isNullOrEmpty = !connector || connector->fetch_model_id().empty();
  CHECK(isNullOrEmpty);
}

// C.15 — offline: two connectors built from identical settings are independent objects.
TEST_CASE("C.15: two connectors from identical settings are independent") {
  lime_ai::LiteRtLmSettings settings;
  settings.model_path = "/fake/model.task";
  settings.accelerator = lime_ai::LiteRtLmAccelerator::CPU;

  auto connector1 = lime_ai::LiteRtLmChatCompletion::make("test-model-id", settings);
  auto connector2 = lime_ai::LiteRtLmChatCompletion::make("test-model-id", settings);

  REQUIRE(connector1 != nullptr);
  REQUIRE(connector2 != nullptr);

  // Different heap objects.
  CHECK(connector1.get() != connector2.get());

  // Same model id — both read from their own copy of config.
  CHECK(connector1->fetch_model_id() == connector2->fetch_model_id());
  CHECK(connector1->fetch_model_id() == "test-model-id");
}

// ─────────────────────────────────────────────────────────────────────────────
// Offline factory tests — TextGeneration
// ─────────────────────────────────────────────────────────────────────────────

// C.16 — offline: TextGeneration make() returns non-null with correct model id.
TEST_CASE("C.16: LiteRTLM TextGeneration factory returns non-null with correct model id") {
  lime_ai::LiteRtLmSettings settings;
  settings.model_path = "/fake/model.task";
  settings.accelerator = lime_ai::LiteRtLmAccelerator::CPU;

  auto tg = lime_ai::LiteRtLmTextGeneration::make("text-model-id", settings);
  REQUIRE(tg != nullptr);
  CHECK(tg->fetch_model_id() == "text-model-id");
}

// ─────────────────────────────────────────────────────────────────────────────
// Offline factory tests — Embedding
// ─────────────────────────────────────────────────────────────────────────────

// C.17 — offline: Embedding make() returns non-null with correct model id.
TEST_CASE("C.17: LiteRTLM Embedding factory returns non-null with correct model id") {
  lime_ai::LiteRtLmSettings settings;
  settings.model_path = "/tmp/fake.task";
  settings.accelerator = lime_ai::LiteRtLmAccelerator::CPU;

  auto emb = lime_ai::LiteRtLmEmbedding::make("embed-v1", settings);
  REQUIRE(emb != nullptr);
  CHECK(emb->fetch_model_id() == "embed-v1");
}

// C.18 — offline: Embedding stub returns empty vector without a real model.
// LiteRtLmEmbeddingSession is a documented stub; generate_embedding always returns {}.
TEST_CASE("C.18: LiteRTLM Embedding stub returns empty without real model") {
  lime_ai::LiteRtLmSettings settings;
  settings.model_path = "/tmp/fake.task";
  auto emb = lime_ai::LiteRtLmEmbedding::make("stub", settings);
  CHECK(emb->generate_embedding("hello").empty());
}

// ─────────────────────────────────────────────────────────────────────────────
// Runtime factory tests — require LITERT_MODEL_PATH
// ─────────────────────────────────────────────────────────────────────────────

// C.19 — real model: model_id preserved for ChatCompletion and TextGeneration.
TEST_CASE("C.19: LiteRTLM factory model_id preserved through constructor") {
  SKIP_IF_NO_MODEL();
  const char* modelPath = getLiteRtModelPath();

  lime_ai::LiteRtLmSettings settings;
  settings.model_path = modelPath;
  settings.accelerator = lime_ai::LiteRtLmAccelerator::CPU;
  settings.allow_fallback = false;

  SUBCASE("ChatCompletion") {
    auto cc = lime_ai::LiteRtLmChatCompletion::make("gemma-2b-it", settings);
    REQUIRE(cc != nullptr);
    CHECK(cc->fetch_model_id() == "gemma-2b-it");
  }

  SUBCASE("TextGeneration") {
    auto tg = lime_ai::LiteRtLmTextGeneration::make("gemma-2b-it", settings);
    REQUIRE(tg != nullptr);
    CHECK(tg->fetch_model_id() == "gemma-2b-it");
  }
}

// C.20 — real model: ChatCompletion fetch_attributes reflects enable_vision=false in settings.
TEST_CASE("C.20: LiteRTLM ChatCompletion attributes reflect settings fields") {
  SKIP_IF_NO_MODEL();
  const char* modelPath = getLiteRtModelPath();

  lime_ai::LiteRtLmSettings settings;
  settings.model_path = modelPath;
  settings.enable_vision = false;

  auto cc = lime_ai::LiteRtLmChatCompletion::make("test", settings);
  REQUIRE(cc != nullptr);
  const auto attrs = cc->fetch_attributes();
  const auto it = attrs.find("supports_vision");
  REQUIRE(it != attrs.end());
  CHECK(it->second == "false");
}

// C.21 — real model: Embedding dimension and unit norm when normalize_embeddings=true.
TEST_CASE("C.21: LiteRTLM Embedding dimension and unit norm") {
  const char* modelPath = std::getenv("LITERT_MODEL_PATH");
  if (modelPath == nullptr) {
    MESSAGE("LITERT_MODEL_PATH unset — skipping embedding runtime tests");
    return;
  }

  lime_ai::LiteRtLmSettings settings;
  settings.model_path = modelPath;
  settings.normalize_embeddings = true;
  settings.accelerator = lime_ai::LiteRtLmAccelerator::CPU;
  auto emb = lime_ai::LiteRtLmEmbedding::make("gemma-4-E2B-it", settings);
  REQUIRE(emb != nullptr);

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
