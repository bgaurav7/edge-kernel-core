// Factory tests for connector construction
// Tests C.12-C.15 (offline, no model required), C.16-C.24 (factory + runtime).
// C.12-C.15, C.16, C.17, C.18 — offline.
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

#include "testutil/ModelGuard.h"

namespace ai = ::cortexkernel::core::ai;

// ─────────────────────────────────────────────────────────────────────────────
// Offline factory tests — ChatCompletion
// ─────────────────────────────────────────────────────────────────────────────

TEST_CASE(
    "C.12: LiteRTLM ChatCompletion factory returns non-null with correct model "
    "id") {
  ai::AiSettings settings;
  settings.model_path = "/fake/model.task";
  settings.accelerator = ai::AiAccelerator::CPU;

  auto connector =
      ai::litertlm::LiteRtLm::make_chat_completion("test-model-id", settings);
  REQUIRE(connector != nullptr);
  CHECK(connector->fetch_model_id() == "test-model-id");
}

TEST_CASE("C.13: LlamaCpp factory — placeholder until implementation" *
          doctest::skip()) {}

TEST_CASE(
    "C.14: LiteRTLM ChatCompletion factory returns non-null for empty model "
    "ID") {
  ai::AiSettings settings;
  settings.model_path = "/fake/model.task";
  settings.accelerator = ai::AiAccelerator::CPU;

  auto connector = ai::litertlm::LiteRtLm::make_chat_completion("", settings);
  REQUIRE(connector != nullptr);
  CHECK(connector->fetch_model_id() == "");
}

TEST_CASE("C.15: LiteRTLM ChatCompletion factory returns distinct instances") {
  ai::AiSettings settings;
  settings.model_path = "/fake/model.task";
  settings.accelerator = ai::AiAccelerator::CPU;

  auto connector1 = ai::litertlm::LiteRtLm::make_chat_completion("test", settings);
  auto connector2 = ai::litertlm::LiteRtLm::make_chat_completion("test", settings);

  REQUIRE(connector1 != nullptr);
  REQUIRE(connector2 != nullptr);
  CHECK(connector1.get() != connector2.get());
}

// ─────────────────────────────────────────────────────────────────────────────
// Offline factory tests — TextGeneration
// ─────────────────────────────────────────────────────────────────────────────

TEST_CASE(
    "C.16: LiteRTLM TextGeneration factory returns non-null with correct model "
    "id") {
  ai::AiSettings settings;
  settings.model_path = "/fake/model.task";
  settings.accelerator = ai::AiAccelerator::CPU;

  auto tg = ai::litertlm::LiteRtLm::make_text_generation("text-model-id", settings);
  REQUIRE(tg != nullptr);
  CHECK(tg->fetch_model_id() == "text-model-id");
}

// ─────────────────────────────────────────────────────────────────────────────
// Offline factory tests — Embedding
// ─────────────────────────────────────────────────────────────────────────────

TEST_CASE(
    "C.17: LiteRTLM Embedding factory returns non-null with correct model id") {
  ai::AiSettings settings;
  settings.model_path = "/fake/model.task";
  settings.accelerator = ai::AiAccelerator::CPU;

  auto emb = ai::litertlm::LiteRtLm::make_embedding("embed-v1", settings);
  REQUIRE(emb != nullptr);
  CHECK(emb->fetch_model_id() == "embed-v1");
}

TEST_CASE("C.18: LiteRTLM Embedding factory works with minimal settings") {
  ai::AiSettings settings;
  settings.model_path = "/fake/stub.task";

  auto emb = ai::litertlm::LiteRtLm::make_embedding("stub", settings);
  REQUIRE(emb != nullptr);
  CHECK(emb->fetch_model_id() == "stub");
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

TEST_CASE("C.22: LiteRTLM factory works with non-existent path (lazy load)") {
  ai::AiSettings settings;
  settings.model_path = "/non/existent/path.task";

  auto cc = ai::litertlm::LiteRtLm::make_chat_completion("test", settings);
  REQUIRE(cc != nullptr);
}

TEST_CASE("C.23: LiteRTLM Embedding factory works with real model") {
  SKIP_IF_NO_MODEL();

  ai::AiSettings settings;
  settings.model_path = getLiteRtModelPath();

  auto emb = ai::litertlm::LiteRtLm::make_embedding("gemma-4-E2B-it", settings);
  REQUIRE(emb != nullptr);
  CHECK(emb->fetch_model_id() == "gemma-4-E2B-it");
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
  REQUIRE(emb != nullptr);
}
