// Blocking inference obeys cancel and shutdown, and always gives back its slot.

#include <doctest/doctest.h>

#include <chrono>
#include <functional>
#include <future>
#include <memory>
#include <stdexcept>

#include "ai/runtime/cancellation/CancellationScope.h"
#include "ai/runtime/connector/SyncInferenceJob.h"
#include "ai/runtime/governance/ResourceGovernor.h"
#include "ai/runtime/host/RuntimeHost.h"
#include "ai/runtime/scheduler/GlobalInferenceScheduler.h"

namespace runtime = ::edgekernel::ai::runtime;

namespace {

struct BlockingJob : runtime::IInferenceJob {
  std::function<void()> on_execute;
  int executions = 0;
  int cancels = 0;

  void execute() override {
    ++executions;
    if (on_execute) on_execute();
  }
  void cancel() override { ++cancels; }
};

std::shared_ptr<BlockingJob> jobWithScope() {
  auto job = std::make_shared<BlockingJob>();
  job->setCancellation(runtime::CancellationScope::create("request"));
  return job;
}

runtime::RuntimeHost& freshHost() {
  auto& host = runtime::RuntimeHost::instance();
  host.resetForTest();
  return host;
}

}  // namespace

TEST_SUITE("ai::runtime sync inference") {
  TEST_CASE("an already cancelled request does not run") {
    auto& host = freshHost();
    auto job = jobWithScope();
    job->cancellation()->cancel();

    host.scheduler().executeSync(job);

    CHECK(job->executions == 0);
    CHECK(static_cast<int>(job->state()) ==
          static_cast<int>(runtime::RequestState::CANCELLED));
    CHECK(host.governor().activeCount() == 0);
    CHECK(host.governor().queuedCount() == 0);
  }

  TEST_CASE("cancelling the scope while it runs reaches the job") {
    auto& host = freshHost();
    auto job = jobWithScope();
    job->on_execute = [&] { job->cancellation()->cancel(); };

    host.scheduler().executeSync(job);

    CHECK(job->cancels == 1);
    CHECK(static_cast<int>(job->state()) ==
          static_cast<int>(runtime::RequestState::CANCELLED));
  }

  TEST_CASE("cancelAll reaches a blocking request") {
    auto& host = freshHost();
    auto job = jobWithScope();
    job->on_execute = [&] { host.scheduler().cancelAll(); };

    host.scheduler().executeSync(job);

    CHECK(job->cancels >= 1);
    CHECK(static_cast<int>(job->state()) ==
          static_cast<int>(runtime::RequestState::CANCELLED));
  }

  TEST_CASE("nothing runs after shutdown") {
    auto& host = freshHost();
    host.scheduler().shutdown();
    auto job = jobWithScope();

    CHECK_FALSE(host.scheduler().executeSync(job));

    CHECK(job->executions == 0);
    CHECK(host.governor().queuedCount() == 0);
  }

  TEST_CASE(
      "a throwing request is reported as failed and gives back its slot") {
    auto& host = freshHost();
    auto job = jobWithScope();
    job->on_execute = [] { throw std::runtime_error("backend failed"); };

    CHECK_NOTHROW(host.scheduler().executeSync(job));

    CHECK(static_cast<int>(job->state()) ==
          static_cast<int>(runtime::RequestState::FAILED));
    CHECK(job->cancels == 1);
    CHECK(host.governor().activeCount() == 0);
  }

  TEST_CASE(
      "a SyncInferenceJob turns a backend exception into an error result") {
    struct ThrowingSession : runtime::IBackendSession {
      runtime::RuntimeResponse execute(
          const runtime::RuntimeRequest&) override {
        throw std::runtime_error("vendor exploded");
      }
      std::shared_ptr<runtime::IInferenceJob> executeStreaming(
          const runtime::RuntimeRequest&) override {
        return nullptr;
      }
      runtime::EmbeddingResult executeEmbedding(
          const runtime::RuntimeRequest&) override {
        return runtime::EmbeddingResult::failure("unused");
      }
      void reset() override {}
      void cancel() override {}
    };
    runtime::SyncInferenceJob job;
    job.session = std::make_shared<ThrowingSession>();

    CHECK_NOTHROW(job.execute());

    CHECK(static_cast<int>(job.state()) ==
          static_cast<int>(runtime::RequestState::FAILED));
    CHECK(job.response.result.finish_reason ==
          ::edgekernel::core::ai::FinishReason::OTHER);
  }

  TEST_CASE("a throwing queued job does not end the worker") {
    auto& host = freshHost();
    auto bad = std::make_shared<BlockingJob>();
    bad->on_execute = [] { throw std::runtime_error("job failed"); };
    auto good = std::make_shared<BlockingJob>();
    std::promise<void> ran;
    auto ran_future = ran.get_future();
    good->on_execute = [&ran] { ran.set_value(); };

    host.scheduler().submit(bad);
    host.scheduler().submit(good);

    CHECK(ran_future.wait_for(std::chrono::seconds(5)) ==
          std::future_status::ready);
    CHECK(static_cast<int>(bad->state()) ==
          static_cast<int>(runtime::RequestState::FAILED));
  }

  TEST_CASE("cancelling a SyncInferenceJob cancels its scope") {
    runtime::SyncInferenceJob job;
    auto scope = runtime::CancellationScope::create("request");
    job.setCancellation(scope);

    job.cancel();

    CHECK(scope->isCancelled());
  }
}
