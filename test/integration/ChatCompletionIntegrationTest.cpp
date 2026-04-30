#include <doctest/doctest.h>

#ifdef CK_WITH_LITERTLM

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
  cfg.modelId = "gemma-4-E2B-it";
  cfg.engineConfig.modelPath = modelPath();
  cfg.engineConfig.accelerator = ck_ai::LiteRtLmAccelerator::CPU;
  return std::make_shared<ck_lm::LiteRtLmChatCompletion>(cfg);
}

}  // namespace

TEST_SUITE("LiteRtLmChatCompletion [integration]") {

  TEST_CASE("single turn — non-empty response, STOP") {
    if (modelPath().empty()) {
      MESSAGE("LITERT_MODEL_PATH unset — skipping");
      return;
    }
    auto connector = makeConnector();
    auto result =
        connector->run_completion({makeUserMsg("Say hello.")}, ck_core::ExecutionSettings{});
    CHECK(!result.text.empty());
    CHECK(result.finish_reason == ck_core::FinishReason::STOP);
  }

  TEST_CASE("multi-turn — 3 turns, response references prior context") {
    if (modelPath().empty()) {
      MESSAGE("LITERT_MODEL_PATH unset — skipping");
      return;
    }
    auto connector = makeConnector();

    auto r1 = connector->run_completion({makeUserMsg("My name is Alex.")},
                                        ck_core::ExecutionSettings{});
    REQUIRE(!r1.text.empty());

    auto r2 = connector->run_completion(
        {makeUserMsg("My name is Alex."), makeAssistantMsg(r1.text),
         makeUserMsg("What is my name?")},
        ck_core::ExecutionSettings{});
    REQUIRE(!r2.text.empty());
    CHECK(r2.text.find("Alex") != std::string::npos);
    CHECK(r2.finish_reason == ck_core::FinishReason::STOP);

    auto r3 = connector->run_completion(
        {makeUserMsg("My name is Alex."), makeAssistantMsg(r1.text),
         makeUserMsg("What is my name?"), makeAssistantMsg(r2.text),
         makeUserMsg("Say my name one more time.")},
        ck_core::ExecutionSettings{});
    REQUIRE(!r3.text.empty());
    CHECK(r3.text.find("Alex") != std::string::npos);
    CHECK(r3.finish_reason == ck_core::FinishReason::STOP);
  }

  TEST_CASE("SYSTEM message — placed in Preface") {
    if (modelPath().empty()) {
      MESSAGE("LITERT_MODEL_PATH unset — skipping");
      return;
    }
    auto connector = makeConnector();
    auto result = connector->run_completion(
        {makeSystemMsg("You are a helpful assistant."), makeUserMsg("How are you?")},
        ck_core::ExecutionSettings{});
    REQUIRE(!result.text.empty());
    CHECK(result.finish_reason == ck_core::FinishReason::STOP);
  }

  TEST_CASE("maxTokens bounds response length") {
    if (modelPath().empty()) {
      MESSAGE("LITERT_MODEL_PATH unset — skipping");
      return;
    }
    auto connector = makeConnector();
    ck_core::ExecutionSettings settings;
    settings.max_tokens = 10;
    auto result = connector->run_completion(
        {makeUserMsg("Write a very long essay about the history of the world.")}, settings);
    REQUIRE(!result.text.empty());
    int wordCount =
        static_cast<int>(std::count(result.text.begin(), result.text.end(), ' ')) + 1;
    CHECK(wordCount < 30);
  }

  TEST_CASE("temperature and top_p — non-empty response, no crash") {
    if (modelPath().empty()) {
      MESSAGE("LITERT_MODEL_PATH unset — skipping");
      return;
    }
    auto connector = makeConnector();
    ck_core::ExecutionSettings settings;
    settings.temperature = 0.8f;
    settings.top_p = 0.9f;
    auto result = connector->run_completion({makeUserMsg("Tell me a joke.")}, settings);
    CHECK(!result.text.empty());
    CHECK(result.finish_reason == ck_core::FinishReason::STOP);
  }

  TEST_CASE("empty history — returns error InferenceResult, no crash") {
    if (modelPath().empty()) {
      MESSAGE("LITERT_MODEL_PATH unset — skipping");
      return;
    }
    auto connector = makeConnector();
    auto result = connector->run_completion({}, ck_core::ExecutionSettings{});
    CHECK(result.finish_reason == ck_core::FinishReason::OTHER);
    CHECK(result.text.empty());
    CHECK(result.metadata.count("error") > 0);
  }

  TEST_CASE("fetchModelInfo — non-empty modelId, expected attributes") {
    if (modelPath().empty()) {
      MESSAGE("LITERT_MODEL_PATH unset — skipping");
      return;
    }
    auto connector = makeConnector();
    auto info = connector->fetch_model_info();
    CHECK(!info.model_id.empty());
    CHECK(info.attributes.count("streaming_capability") > 0);
    CHECK(info.attributes.count("supports_vision") > 0);
  }
}

#endif  // CK_WITH_LITERTLM
