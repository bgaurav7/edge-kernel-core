#include <doctest/doctest.h>
#include <edgekernel/core/ai/AiSettings.h>
#include <edgekernel/core/ai/ChatCompletionConnector.h>
#include <edgekernel/core/ai/EmbeddingGenerationConnector.h>
#include <edgekernel/core/ai/ExecutionSettings.h>
#include <edgekernel/core/ai/TextGenerationConnector.h>
#include <edgekernel/core/ai/litertlm/LiteRtLm.h>

#ifdef EDGEKERNEL_WITH_LITERTLM
#include "LiteRtLmChatCompletion.h"
#include "testutil/ConnectorTestFixture.h"
#include "testutil/ModelGuard.h"
#include "testutil/RuntimeTestBootstrap.h"
#endif

#include <cstdlib>
#include <optional>
#include <string>

namespace ai = ::edgekernel::core::ai;

TEST_CASE("AiSettings defaults match IDL contract") {
  ai::AiSettings s;
  CHECK(s.model_path.empty());
  CHECK(s.accelerator == ai::AiAccelerator::AUTO);
  CHECK(s.allow_fallback == true);
  CHECK(s.enable_vision == false);
  CHECK(s.enable_audio == false);
  CHECK(s.normalize_embeddings == true);
  CHECK(s.wait_timeout_seconds == 30);
  CHECK(s.model_family == ai::AiModelFamily::AUTO);
  CHECK(s.enable_speculative_decoding == true);
}

TEST_CASE("ExecutionSettings optional tool_choice absent by default") {
  ai::ExecutionSettings s;
  CHECK_FALSE(s.tool_choice.has_value());
  CHECK(s.enable_thinking == false);
}

#ifdef EDGEKERNEL_WITH_LITERTLM
TEST_CASE("Full pipeline: AiSettings → factory → completion") {
  SKIP_IF_NO_MODEL();
  const char* modelPath = std::getenv("LITERT_MODEL_PATH");
  TestUtil::ensureRuntimeBootstrapped();

  ai::AiSettings settings;
  settings.model_path = std::getenv("LITERT_MODEL_PATH");
  settings.accelerator = ai::AiAccelerator::CPU;
  auto cc = ai::litertlm::LiteRtLm::make_chat_completion(modelPath, settings);
  REQUIRE(cc != nullptr);

  ai::ChatMessage userMsg;
  userMsg.role = ai::ChatRole::USER;
  ai::ContentPart part;
  part.type = ai::ContentPartType::TEXT;
  part.text = "Respond with one word only: OK";
  userMsg.parts = {part};

  ai::ExecutionSettings execSettings;
  execSettings.max_tokens = 128;

  const auto result = cc->run_completion({userMsg}, execSettings);
  INFO("actual LLM output: '", result.text, "'");
  CHECK_FALSE(result.text.empty());
}
#endif
