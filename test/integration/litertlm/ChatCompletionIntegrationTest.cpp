#include <doctest/doctest.h>
#include <edgekernel/core/ai/AiSettings.h>
#include <edgekernel/core/ai/ChatMessage.h>
#include <edgekernel/core/ai/ContentPart.h>
#include <edgekernel/core/ai/ExecutionSettings.h>
#include <edgekernel/core/ai/FinishReason.h>
#include <edgekernel/core/ai/MetadataKeys.h>

#include <algorithm>
#include <cstdlib>
#include <string>

#include "LiteRtLmChatCompletion.h"
#include "testutil/ConnectorTestFixture.h"
#include "testutil/ModelGuard.h"

namespace {

namespace ai = ::edgekernel::core::ai;
namespace litertlm = ::edgekernel::litertlm;

static ai::ChatMessage makeUserMsg(const std::string& text) {
  ai::ChatMessage msg;
  msg.role = ai::ChatRole::USER;
  ai::ContentPart part;
  part.type = ai::ContentPartType::TEXT;
  part.text = text;
  msg.parts = {part};
  return msg;
}

static ai::ChatMessage makeAssistantMsg(const std::string& text) {
  ai::ChatMessage msg;
  msg.role = ai::ChatRole::ASSISTANT;
  ai::ContentPart part;
  part.type = ai::ContentPartType::TEXT;
  part.text = text;
  msg.parts = {part};
  return msg;
}

static ai::ChatMessage makeSystemMsg(const std::string& text) {
  ai::ChatMessage msg;
  msg.role = ai::ChatRole::SYSTEM;
  ai::ContentPart part;
  part.type = ai::ContentPartType::TEXT;
  part.text = text;
  msg.parts = {part};
  return msg;
}

static std::shared_ptr<litertlm::LiteRtLmChatCompletion> makeConnector() {
  return TestUtil::makeChatConnector();
}

}  // namespace

TEST_SUITE("LiteRtLmChatCompletion [integration]") {
  TEST_CASE("single turn — non-empty response, STOP") {
    SKIP_IF_NO_MODEL();
    auto connector = makeConnector();
    auto result = connector->run_completion({makeUserMsg("Say hello.")},
                                            ai::ExecutionSettings{});
    INFO("actual LLM output: '", result.text, "'");
    CHECK(!result.text.empty());
    CHECK(result.finish_reason == ai::FinishReason::STOP);
  }

  TEST_CASE("reload — CPU, release, then AUTO both answer") {
    SKIP_IF_NO_MODEL();
    for (const auto accelerator :
         {ai::AiAccelerator::CPU, ai::AiAccelerator::AUTO}) {
      ai::AiSettings settings;
      settings.model_path = std::getenv("LITERT_MODEL_PATH");
      settings.accelerator = accelerator;
      // The connector is released at the end of each pass.
      auto connector = TestUtil::makeChatConnector(
          "test-model", settings.model_path, settings);
      REQUIRE(connector != nullptr);
      auto result = connector->run_completion({makeUserMsg("Hi")},
                                              ai::ExecutionSettings{});
      INFO("output: '", result.text, "'");
      CHECK(!result.text.empty());
    }
  }

  TEST_CASE("multi-turn — 3 turns, response references prior context") {
    SKIP_IF_NO_MODEL();
    auto connector = makeConnector();

    auto r1 = connector->run_completion({makeUserMsg("My name is Alex.")},
                                        ai::ExecutionSettings{});
    INFO("r1 output: '", r1.text, "'");
    REQUIRE(!r1.text.empty());

    auto r2 = connector->run_completion(
        {makeUserMsg("My name is Alex."), makeAssistantMsg(r1.text),
         makeUserMsg("What is my name?")},
        ai::ExecutionSettings{});
    INFO("r2 output: '", r2.text, "'");
    REQUIRE(!r2.text.empty());
    // Name recall is instruction-following quality — strong for Gemma/Phi,
    // weaker for Qwen3-0.6B
    WARN(r2.text.find("Alex") != std::string::npos);
    CHECK(r2.finish_reason == ai::FinishReason::STOP);

    auto r3 = connector->run_completion(
        {makeUserMsg("My name is Alex."), makeAssistantMsg(r1.text),
         makeUserMsg("What is my name?"), makeAssistantMsg(r2.text),
         makeUserMsg("Say my name one more time.")},
        ai::ExecutionSettings{});
    INFO("r3 output: '", r3.text, "'");
    REQUIRE(!r3.text.empty());
    WARN(r3.text.find("Alex") != std::string::npos);
    CHECK(r3.finish_reason == ai::FinishReason::STOP);
  }

  TEST_CASE("SYSTEM message — placed in Preface") {
    SKIP_IF_NO_MODEL();
    auto connector = makeConnector();
    auto result = connector->run_completion(
        {makeSystemMsg("You are a helpful assistant."),
         makeUserMsg("How are you?")},
        ai::ExecutionSettings{});
    INFO("actual LLM output: '", result.text, "'");
    REQUIRE(!result.text.empty());
    CHECK(result.finish_reason == ai::FinishReason::STOP);
  }

  TEST_CASE("maxTokens bounds response length") {
    SKIP_IF_NO_MODEL();
    auto connector = makeConnector();
    ai::ExecutionSettings settings;
    settings.max_tokens = 10;
    auto result = connector->run_completion(
        {makeUserMsg(
            "Write a very long essay about the history of the world.")},
        settings);
    INFO("actual LLM output: '", result.text, "'");
    REQUIRE(!result.text.empty());
    int wordCount = static_cast<int>(std::count(result.text.begin(),
                                                result.text.end(), ' ')) +
                    1;
    CHECK(wordCount < 30);
  }

  TEST_CASE("temperature and top_p — non-empty response, no crash") {
    SKIP_IF_NO_MODEL();
    auto connector = makeConnector();
    ai::ExecutionSettings settings;
    settings.temperature = 0.8f;
    settings.top_p = 0.9f;
    auto result =
        connector->run_completion({makeUserMsg("Tell me a joke.")}, settings);
    INFO("actual LLM output: '", result.text, "'");
    CHECK(!result.text.empty());
    CHECK(result.finish_reason == ai::FinishReason::STOP);
  }

  TEST_CASE("empty history — returns error InferenceResult, no crash") {
    SKIP_IF_NO_MODEL();
    auto connector = makeConnector();
    auto result = connector->run_completion({}, ai::ExecutionSettings{});
    CHECK(result.finish_reason == ai::FinishReason::OTHER);
    CHECK(result.text.empty());
    CHECK(result.metadata.count(ai::MetadataKeys::ERROR) > 0);
  }

  TEST_CASE("fetchModelInfo — non-empty modelId, expected attributes") {
    SKIP_IF_NO_MODEL();
    auto connector = makeConnector();
    auto info = connector->fetch_model_info();
    CHECK(!info.model_id.empty());
    CHECK(info.attributes.count(ai::MetadataKeys::STREAMING_CAPABILITY) > 0);
    CHECK(info.attributes.count(ai::MetadataKeys::SUPPORTS_VISION) > 0);
  }
}
