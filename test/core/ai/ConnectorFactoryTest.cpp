// Factory tests for connector construction
// Tests C.12-C.15
// Offline — no model file required for any test in this file.
// C.13 is a stub for LlamaCpp (not implemented yet).
//
// RUN UNDER: make test (no model needed)

#include <doctest/doctest.h>

#include "LiteRtLmChatCompletion.h"

#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtLmAccelerator.h>
#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtLmSettings.h>

#include <memory>
#include <string>

namespace {

namespace lime_ai = com::cortexswarm::cortexkernel::ai::litertlm;

}  // namespace

// C.12 — offline: make() returns non-null with correct model id.
// make() calls std::make_shared<LiteRtLmChatCompletion>(config) — no model I/O.
// Confirmed offline-safe by LiteRtLmFactories.cpp and LiteRtLmTextGenerationTest Test 6.1.
TEST_CASE("C.12: LiteRTLM factory returns non-null with correct model id") {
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
