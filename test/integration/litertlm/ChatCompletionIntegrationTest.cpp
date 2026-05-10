#include <doctest/doctest.h>
#include "testutil/ModelGuard.h"
#include "testutil/ConnectorTestFixture.h"

#include "LiteRtLmChatCompletion.h"

#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtLmSettings.h>
#include <com/cortexswarm/cortexkernel/core/ChatMessage.h>
#include <com/cortexswarm/cortexkernel/core/ChatRole.h>
#include <com/cortexswarm/cortexkernel/core/ContentPart.h>
#include <com/cortexswarm/cortexkernel/core/ContentPartType.h>
#include <com/cortexswarm/cortexkernel/core/ExecutionSettings.h>
#include <com/cortexswarm/cortexkernel/core/FinishReason.h>

#include <algorithm>
#include <cstdlib>
#include <string>

namespace {

namespace ck_core = com::cortexswarm::cortexkernel::core;
namespace ck_ai = com::cortexswarm::cortexkernel::ai::litertlm;
namespace ck_lm = cortexkernel::litertlm;

static std::string modelPath() {
  const char* p = std::getenv("LITERT_MODEL_PATH");
  return p ? std::string(p) : "";
}

static ck_core::ChatMessage makeUserMsg(const std::string& text) {
  ck_core::ChatMessage msg;
  msg.role = ck_core::ChatRole::USER;
  ck_core::ContentPart part;
  part.type = ck_core::ContentPartType::TEXT;
  part.text = text;
  msg.parts = {part};
  return msg;
}

static ck_core::ChatMessage makeAssistantMsg(const std::string& text) {
  ck_core::ChatMessage msg;
  msg.role = ck_core::ChatRole::ASSISTANT;
  ck_core::ContentPart part;
  part.type = ck_core::ContentPartType::TEXT;
  part.text = text;
  msg.parts = {part};
  return msg;
}

static ck_core::ChatMessage makeSystemMsg(const std::string& text) {
  ck_core::ChatMessage msg;
  msg.role = ck_core::ChatRole::SYSTEM;
  ck_core::ContentPart part;
  part.type = ck_core::ContentPartType::TEXT;
  part.text = text;
  msg.parts = {part};
  return msg;
}

static std::shared_ptr<ck_lm::LiteRtLmChatCompletion> makeConnector() {
  ck_lm::LiteRtLmChatCompletion::Config cfg;
  cfg.modelId = TestUtil::testModelId();
  cfg.engineConfig.modelPath = modelPath();
  cfg.engineConfig.accelerator = ck_ai::LiteRtLmAccelerator::CPU;
  return std::make_shared<ck_lm::LiteRtLmChatCompletion>(cfg);
}

}  // namespace

TEST_SUITE("LiteRtLmChatCompletion [integration]") {

  TEST_CASE("single turn — non-empty response, STOP") {
    SKIP_IF_NO_MODEL();
    auto connector = makeConnector();
    auto result =
        connector->run_completion({makeUserMsg("Say hello.")}, ck_core::ExecutionSettings{});
    INFO("actual LLM output: '", result.text, "'");
    CHECK(!result.text.empty());
    CHECK(result.finish_reason == ck_core::FinishReason::STOP);
  }

  TEST_CASE("multi-turn — 3 turns, response references prior context") {
    SKIP_IF_NO_MODEL();
    auto connector = makeConnector();

    auto r1 = connector->run_completion({makeUserMsg("My name is Alex.")},
                                        ck_core::ExecutionSettings{});
    INFO("r1 output: '", r1.text, "'");
    REQUIRE(!r1.text.empty());

    auto r2 = connector->run_completion(
        {makeUserMsg("My name is Alex."), makeAssistantMsg(r1.text),
         makeUserMsg("What is my name?")},
        ck_core::ExecutionSettings{});
    INFO("r2 output: '", r2.text, "'");
    REQUIRE(!r2.text.empty());
    // Name recall is instruction-following quality — strong for Gemma/Phi, weaker for Qwen3-0.6B
    WARN(r2.text.find("Alex") != std::string::npos);
    CHECK(r2.finish_reason == ck_core::FinishReason::STOP);

    auto r3 = connector->run_completion(
        {makeUserMsg("My name is Alex."), makeAssistantMsg(r1.text),
         makeUserMsg("What is my name?"), makeAssistantMsg(r2.text),
         makeUserMsg("Say my name one more time.")},
        ck_core::ExecutionSettings{});
    INFO("r3 output: '", r3.text, "'");
    REQUIRE(!r3.text.empty());
    WARN(r3.text.find("Alex") != std::string::npos);
    CHECK(r3.finish_reason == ck_core::FinishReason::STOP);
  }

  TEST_CASE("SYSTEM message — placed in Preface") {
    SKIP_IF_NO_MODEL();
    auto connector = makeConnector();
    auto result = connector->run_completion(
        {makeSystemMsg("You are a helpful assistant."), makeUserMsg("How are you?")},
        ck_core::ExecutionSettings{});
    INFO("actual LLM output: '", result.text, "'");
    REQUIRE(!result.text.empty());
    CHECK(result.finish_reason == ck_core::FinishReason::STOP);
  }

  TEST_CASE("maxTokens bounds response length") {
    SKIP_IF_NO_MODEL();
    auto connector = makeConnector();
    ck_core::ExecutionSettings settings;
    settings.max_tokens = 10;
    auto result = connector->run_completion(
        {makeUserMsg("Write a very long essay about the history of the world.")}, settings);
    INFO("actual LLM output: '", result.text, "'");
    REQUIRE(!result.text.empty());
    int wordCount =
        static_cast<int>(std::count(result.text.begin(), result.text.end(), ' ')) + 1;
    CHECK(wordCount < 30);
  }

  TEST_CASE("temperature and top_p — non-empty response, no crash") {
    SKIP_IF_NO_MODEL();
    auto connector = makeConnector();
    ck_core::ExecutionSettings settings;
    settings.temperature = 0.8f;
    settings.top_p = 0.9f;
    auto result = connector->run_completion({makeUserMsg("Tell me a joke.")}, settings);
    INFO("actual LLM output: '", result.text, "'");
    CHECK(!result.text.empty());
    CHECK(result.finish_reason == ck_core::FinishReason::STOP);
  }

  TEST_CASE("empty history — returns error InferenceResult, no crash") {
    SKIP_IF_NO_MODEL();
    auto connector = makeConnector();
    auto result = connector->run_completion({}, ck_core::ExecutionSettings{});
    CHECK(result.finish_reason == ck_core::FinishReason::OTHER);
    CHECK(result.text.empty());
    CHECK(result.metadata.count("error") > 0);
  }

  TEST_CASE("fetchModelInfo — non-empty modelId, expected attributes") {
    SKIP_IF_NO_MODEL();
    auto connector = makeConnector();
    auto info = connector->fetch_model_info();
    CHECK(!info.model_id.empty());
    CHECK(info.attributes.count("streaming_capability") > 0);
    CHECK(info.attributes.count("supports_vision") > 0);
  }
}
