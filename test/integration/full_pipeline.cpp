#include <doctest/doctest.h>

#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtLmSettings.h>
#include <com/cortexswarm/cortexkernel/core/ExecutionSettings.h>

#ifdef CK_WITH_LITERTLM
#include "LiteRtLmChatCompletion.h"
#include "testutil/ConnectorTestFixture.h"
#endif

#include <cstdlib>
#include <optional>
#include <string>

namespace lime_ai = com::cortexswarm::cortexkernel::ai::litertlm;
namespace lime_core = com::cortexswarm::cortexkernel::core;

TEST_CASE("LiteRtLmSettings defaults match IDL contract") {
  lime_ai::LiteRtLmSettings s;
  CHECK(s.model_path.empty());
  CHECK(s.accelerator == lime_ai::LiteRtLmAccelerator::AUTO);
  CHECK(s.allow_fallback == true);
  CHECK(s.enable_vision == false);
  CHECK(s.enable_audio == false);
  CHECK(s.normalize_embeddings == true);
  CHECK(s.wait_timeout_seconds == 30);
  CHECK_FALSE(s.tool_result_format.has_value());
  CHECK(s.model_family == lime_ai::LiteRtLmModelFamily::AUTO);
  CHECK(s.enable_speculative_decoding == true);
}

TEST_CASE("ExecutionSettings optional tool_choice absent by default") {
  lime_core::ExecutionSettings s;
  CHECK_FALSE(s.tool_choice.has_value());
  CHECK(s.enable_thinking == false);
}

#ifdef CK_WITH_LITERTLM
TEST_CASE("Full pipeline: LiteRtLmSettings → factory → completion") {
  const char* modelPath = std::getenv("LITERT_MODEL_PATH");
  if (modelPath == nullptr) {
    MESSAGE("LITERT_MODEL_PATH unset — skipping full pipeline test");
    return;
  }

  lime_ai::LiteRtLmSettings settings;
  settings.model_path = modelPath;
  settings.accelerator = lime_ai::LiteRtLmAccelerator::CPU;
  auto cc = lime_ai::LiteRtLmChatCompletion::make(TestUtil::testModelId(), settings);

  lime_core::ChatMessage userMsg;
  userMsg.role = lime_core::ChatRole::USER;
  lime_core::ContentPart part;
  part.type = lime_core::ContentPartType::TEXT;
  part.text = "Respond with one word only: OK";
  userMsg.parts = {part};

  lime_core::ExecutionSettings execSettings;
  execSettings.max_tokens = 128;

  const auto result = cc->run_completion({userMsg}, execSettings);
  INFO("actual LLM output: '", result.text, "'");
  CHECK_FALSE(result.text.empty());
}
#endif
