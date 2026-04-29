#include <doctest/doctest.h>

#ifdef CK_WITH_LITERTLM

#include "LiteRtChatMapping.h"

#include <com/cortexswarm/cortexkernel/core/ChatMessage.h>
#include <com/cortexswarm/cortexkernel/core/ChatRole.h>
#include <com/cortexswarm/cortexkernel/core/ContentPart.h>
#include <com/cortexswarm/cortexkernel/core/ContentPartType.h>
#include <com/cortexswarm/cortexkernel/core/ExecutionSettings.h>
#include <com/cortexswarm/cortexkernel/core/FinishReason.h>

#include <nlohmann/json.hpp>

namespace ck_core = com::cortexswarm::cortexkernel::core;
namespace ck_lm = cortexkernel::litertlm;

namespace {

ck_core::ChatMessage makeMsg(ck_core::ChatRole role, const std::string& text) {
  ck_core::ChatMessage msg;
  msg.role = role;
  ck_core::ContentPart part;
  part.type = ck_core::ContentPartType::TEXT;
  part.text = text;
  msg.parts = {part};
  return msg;
}

}  // namespace

TEST_SUITE("LiteRtChatMapping — offline unit tests") {

  TEST_CASE("single TEXT part → string content") {
    auto msg = makeMsg(ck_core::ChatRole::USER, "hello");
    auto json = ck_lm::ToLiteRtMessage(msg);
    CHECK(json["role"] == "user");
    CHECK(json["content"] == "hello");
    CHECK(json["content"].is_string());
  }

  TEST_CASE("multiple TEXT parts → concatenated string") {
    ck_core::ChatMessage msg;
    msg.role = ck_core::ChatRole::USER;
    ck_core::ContentPart p1, p2;
    p1.type = ck_core::ContentPartType::TEXT;
    p1.text = "hello ";
    p2.type = ck_core::ContentPartType::TEXT;
    p2.text = "world";
    msg.parts = {p1, p2};

    auto json = ck_lm::ToLiteRtMessage(msg);
    CHECK(json["content"] == "hello world");
    CHECK(json["content"].is_string());
  }

  TEST_CASE("ASSISTANT role → model role string") {
    auto msg = makeMsg(ck_core::ChatRole::ASSISTANT, "hi");
    auto json = ck_lm::ToLiteRtMessage(msg);
    CHECK(json["role"] == "model");
  }

  TEST_CASE("SYSTEM role → system role string") {
    auto msg = makeMsg(ck_core::ChatRole::SYSTEM, "be helpful");
    auto json = ck_lm::ToLiteRtMessage(msg);
    CHECK(json["role"] == "system");
  }

  TEST_CASE("USER role → user role string") {
    auto msg = makeMsg(ck_core::ChatRole::USER, "question");
    auto json = ck_lm::ToLiteRtMessage(msg);
    CHECK(json["role"] == "user");
  }

  TEST_CASE("extractText — string content") {
    ::litert::lm::Message response =
        nlohmann::ordered_json{{"role", "model"}, {"content", "The Burj Khalifa is tallest."}};
    auto result = ck_lm::MessageToInferenceResult(response);
    CHECK(result.text == "The Burj Khalifa is tallest.");
  }

  TEST_CASE("extractText — array content with text parts") {
    ::litert::lm::Message response =
        nlohmann::ordered_json{{"role", "model"},
                               {"content", nlohmann::ordered_json::array(
                                               {nlohmann::ordered_json{{"type", "text"},
                                                                       {"text", "Hello "}},
                                                nlohmann::ordered_json{{"type", "text"},
                                                                       {"text", "world"}}})}};
    auto result = ck_lm::MessageToInferenceResult(response);
    CHECK(result.text == "Hello world");
  }

  TEST_CASE("toInferenceResult — non-empty text → STOP") {
    ::litert::lm::Message response =
        nlohmann::ordered_json{{"role", "model"}, {"content", "answer"}};
    auto result = ck_lm::MessageToInferenceResult(response);
    CHECK(result.text == "answer");
    CHECK(result.finish_reason == ck_core::FinishReason::STOP);
  }

  TEST_CASE("toInferenceResult — empty text → OTHER") {
    ::litert::lm::Message response =
        nlohmann::ordered_json{{"role", "model"}, {"content", ""}};
    auto result = ck_lm::MessageToInferenceResult(response);
    CHECK(result.text.empty());
    CHECK(result.finish_reason == ck_core::FinishReason::OTHER);
  }

  TEST_CASE("toInferenceResult — tool_calls present → TOOL_CALL") {
    ::litert::lm::Message response = nlohmann::ordered_json{
        {"role", "model"},
        {"content", ""},
        {"tool_calls", nlohmann::ordered_json::array(
                           {nlohmann::ordered_json{{"id", "call_1"},
                                                   {"name", "get_weather"},
                                                   {"arguments", {{"city", "London"}}}}})}};
    auto result = ck_lm::MessageToInferenceResult(response);
    CHECK(result.finish_reason == ck_core::FinishReason::TOOL_CALL);
    REQUIRE(result.tool_calls.has_value());
    CHECK(!result.tool_calls->empty());
    CHECK((*result.tool_calls)[0].name == "get_weather");
  }

  TEST_CASE("BuildLiteRtPreface — injects prior turns verbatim") {
    ck_core::ExecutionSettings settings;
    std::vector<ck_core::ChatMessage> history = {
        makeMsg(ck_core::ChatRole::SYSTEM, "you are helpful"),
        makeMsg(ck_core::ChatRole::USER, "hello"),
        makeMsg(ck_core::ChatRole::ASSISTANT, "hi"),
        makeMsg(ck_core::ChatRole::USER, "final"),
    };
    // last_idx = 3 → inject history[0..2] into preface
    auto preface = ck_lm::BuildLiteRtPreface(history, settings, 3);
    const auto& jp = std::get<::litert::lm::JsonPreface>(preface);
    REQUIRE(jp.messages.size() == 3);
    CHECK(jp.messages[0]["role"] == "system");
    CHECK(jp.messages[0]["content"] == "you are helpful");
    CHECK(jp.messages[1]["role"] == "user");
    CHECK(jp.messages[2]["role"] == "model");
  }

  TEST_CASE("BuildLiteRtPreface — zero prefaceCount → empty preface messages") {
    ck_core::ExecutionSettings settings;
    std::vector<ck_core::ChatMessage> history = {makeMsg(ck_core::ChatRole::USER, "hello")};
    auto preface = ck_lm::BuildLiteRtPreface(history, settings, 0);
    const auto& jp = std::get<::litert::lm::JsonPreface>(preface);
    CHECK(jp.messages.empty());
  }
}

#endif  // CK_WITH_LITERTLM
