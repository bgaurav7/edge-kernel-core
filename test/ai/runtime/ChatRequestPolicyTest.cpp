#include <doctest/doctest.h>
#include <edgekernel/core/ai/ChatMessage.h>
#include <edgekernel/core/ai/ContentPart.h>

#include <vector>

#include "ai/runtime/policy/ChatRequestPolicy.h"

namespace runtime = ::edgekernel::ai::runtime;
namespace ai = ::edgekernel::core::ai;

TEST_SUITE("ai::runtime::ChatRequestPolicy") {
  TEST_CASE("validateRequest rejects empty history") {
    std::vector<ai::ChatMessage> history;
    auto result = runtime::ChatRequestPolicy::validateRequest(history);
    REQUIRE(result.has_value());
    CHECK(result->metadata[ai::MetadataKeys::ERROR] ==
          "history must not be empty");
  }

  TEST_CASE("validateRequest rejects SYSTEM as last role") {
    std::vector<ai::ChatMessage> history;
    ai::ChatMessage msg;
    msg.role = ai::ChatRole::SYSTEM;
    ai::ContentPart part;
    part.type = ai::ContentPartType::TEXT;
    part.text = "system prompt";
    msg.parts = {part};
    history.push_back(msg);

    auto result = runtime::ChatRequestPolicy::validateRequest(history);
    REQUIRE(result.has_value());
    CHECK(result->metadata[ai::MetadataKeys::ERROR] ==
          "last message must not be SYSTEM role");
  }

  TEST_CASE("validateRequest accepts valid history") {
    std::vector<ai::ChatMessage> history;
    ai::ChatMessage msg;
    msg.role = ai::ChatRole::USER;
    ai::ContentPart part;
    part.type = ai::ContentPartType::TEXT;
    part.text = "hello";
    msg.parts = {part};
    history.push_back(msg);

    auto result = runtime::ChatRequestPolicy::validateRequest(history);
    CHECK_FALSE(result.has_value());
  }
}
