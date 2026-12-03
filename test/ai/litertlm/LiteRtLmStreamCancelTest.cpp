// Cancelling one streaming job reaches its own listener only. No model needed.

#include <doctest/doctest.h>
#include <edgekernel/core/ai/FinishReason.h>

#include <atomic>
#include <chrono>
#include <memory>
#include <thread>

#include "LiteRtLmChatSession.h"
#include "LiteRtLmEngine.h"
#include "ai/runtime/cancellation/CancellationScope.h"
#include "ai/runtime/connector/InferenceSubmission.h"
#include "ai/runtime/governance/ResourceGovernor.h"
#include "ai/runtime/host/RuntimeHost.h"
#include "ai/runtime/interfaces/RuntimeRequestResponse.h"
#include "ai/runtime/scheduler/GlobalInferenceScheduler.h"
#include "ai/runtime/sessions/SessionCoordinator.h"
#include "testutil/FakeStreamingCallback.h"

namespace llm = ::edgekernel::litertlm;
namespace ai = ::edgekernel::core::ai;
namespace runtime = ::edgekernel::ai::runtime;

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
    REQUIRE(job != nullptr);

    job->cancel();

    CHECK(listener->error_count == 1);
    CHECK(listener->complete_count == 0);
  }

  TEST_CASE(
      "cancelling a session cancels its queued streams through the scheduler") {
    auto& host = runtime::RuntimeHost::instance();
    host.resetForTest();

    // Gate job: holds the single worker so both streams stay queued.
    // Stream jobs use a null vendor engine and must never reach execute().
    struct GateJob : runtime::IInferenceJob {
      explicit GateJob(std::atomic<bool>& hold) : hold_(hold) {}
      void execute() override {
        while (hold_.load()) {
          std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
      }
      void cancel() override {}
      std::atomic<bool>& hold_;
    };
    std::atomic<bool> hold_worker{true};
    auto gate = std::make_shared<GateJob>(hold_worker);
    REQUIRE(host.scheduler().submit(gate));
    for (int i = 0; i < 500 && host.governor().activeCount() == 0; ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    REQUIRE(host.governor().activeCount() == 1);

    auto& sessions = host.sessions();
    const auto idA = sessions.createSession(
        "model-a", runtime::SchedulerPriorityTier::NORMAL,
        std::shared_ptr<runtime::CancellationScope>{});
    const auto idB = sessions.createSession(
        "model-b", runtime::SchedulerPriorityTier::NORMAL,
        std::shared_ptr<runtime::CancellationScope>{});
    auto sessionA = fakeSession();
    auto sessionB = fakeSession();
    sessions.getSession(idA)->attachBackendSession(sessionA);
    sessions.getSession(idB)->attachBackendSession(sessionB);

    auto listenerA = std::make_shared<TestUtil::CountingStreamingCallback>();
    auto listenerB = std::make_shared<TestUtil::CountingStreamingCallback>();
    auto jobA = queueStream(*sessionA, listenerA);
    auto jobB = queueStream(*sessionB, listenerB);
    REQUIRE(jobA != nullptr);
    REQUIRE(jobB != nullptr);
    CHECK(runtime::InferenceSubmission::submitStreaming(jobA, idA, listenerA));
    CHECK(runtime::InferenceSubmission::submitStreaming(jobB, idB, listenerB));

    sessions.cancelSession(idA);

    for (int i = 0; i < 500 && listenerA->error_count.load() == 0; ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    CHECK(listenerA->error_count == 1);
    CHECK(listenerB->error_count == 0);

    // Cancel B's whole session so the worker skips it: a stream job with a null
    // vendor engine must never execute.
    sessions.cancelSession(idB);
    hold_worker = false;

    for (int i = 0; i < 500 && (host.governor().activeCount() != 0 ||
                                host.governor().queuedCount() != 0);
         ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    CHECK(host.governor().activeCount() == 0);
    CHECK(host.governor().queuedCount() == 0);
  }
}
