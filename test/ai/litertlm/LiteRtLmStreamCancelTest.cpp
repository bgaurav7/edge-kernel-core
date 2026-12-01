// Cancelling one streaming job reaches its own listener only. No model needed.

#include <doctest/doctest.h>

#include <memory>

#include "LiteRtLmChatSession.h"
#include "LiteRtLmEngine.h"
#include <litekernel/core/ai/FinishReason.h>

#include "ai/runtime/cancellation/CancellationScope.h"
#include "ai/runtime/interfaces/RuntimeRequestResponse.h"
#include "testutil/FakeStreamingCallback.h"

namespace llm = ::litekernel::litertlm;
namespace ai = ::litekernel::core::ai;
namespace runtime = ::litekernel::ai::runtime;

namespace {

std::shared_ptr<llm::LiteRtLmChatSession> fakeSession() {
  return std::make_shared<llm::LiteRtLmChatSession>(
      std::make_shared<llm::LiteRtLmEngine>(
          llm::EngineConfig{}, nullptr, llm::ModelCapabilities{}, false, false,
          llm::EngineCreationTier::REQUESTED));
}

std::shared_ptr<runtime::IInferenceJob> queueStream(
    llm::LiteRtLmChatSession& session,
    std::shared_ptr<TestUtil::CountingStreamingCallback> listener) {
  ai::ContentPart part;
  part.type = ai::ContentPartType::TEXT;
  part.text = "hello";
  ai::ChatMessage message;
  message.role = ai::ChatRole::USER;
  message.parts = {part};
  runtime::RuntimeRequest request;
  request.history = {message};
  request.listener = std::move(listener);
  return session.executeStreaming(request);
}

}  // namespace

TEST_SUITE("LiteRtLmChatSession stream cancel") {
  TEST_CASE("cancelling a queued job ends that stream and no other") {
    auto session = fakeSession();
    auto first = std::make_shared<TestUtil::CountingStreamingCallback>();
    auto second = std::make_shared<TestUtil::CountingStreamingCallback>();
    auto first_job = queueStream(*session, first);
    auto second_job = queueStream(*session, second);
    REQUIRE(first_job != nullptr);
    REQUIRE(second_job != nullptr);

    first_job->cancel();

    CHECK(first->error_count == 1);
    CHECK(second->error_count == 0);
  }

  TEST_CASE("cancelling a job twice reports it once") {
    auto session = fakeSession();
    auto listener = std::make_shared<TestUtil::CountingStreamingCallback>();
    auto job = queueStream(*session, listener);
    REQUIRE(job != nullptr);

    job->cancel();
    job->cancel();

    CHECK(listener->error_count == 1);
  }

  TEST_CASE("a cancelled blocking request is reported as cancelled") {
    auto session = fakeSession();
    ai::ContentPart part;
    part.type = ai::ContentPartType::TEXT;
    part.text = "hello";
    ai::ChatMessage message;
    message.role = ai::ChatRole::USER;
    message.parts = {part};
    runtime::RuntimeRequest request;
    request.history = {message};
    request.cancellation = runtime::CancellationScope::create("request");
    request.cancellation->cancel();

    const auto response = session->execute(request);

    CHECK(response.result.finish_reason == ai::FinishReason::CANCELLED);
  }

  TEST_CASE("cancel on an idle session leaves it usable") {
    auto session = fakeSession();

    session->cancel();
    session->cancel();
    auto listener = std::make_shared<TestUtil::CountingStreamingCallback>();
    auto job = queueStream(*session, listener);

    CHECK(job != nullptr);
    CHECK(listener->error_count == 0);
  }
}
