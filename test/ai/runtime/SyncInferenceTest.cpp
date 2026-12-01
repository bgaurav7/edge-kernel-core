// Blocking inference obeys cancel and shutdown, and always gives back its slot.

#include <doctest/doctest.h>

#include <functional>
#include <memory>
#include <stdexcept>

#include "ai/runtime/cancellation/CancellationScope.h"
#include "ai/runtime/connector/SyncInferenceJob.h"
#include "ai/runtime/governance/ResourceGovernor.h"
#include "ai/runtime/host/RuntimeHost.h"
#include "ai/runtime/scheduler/GlobalInferenceScheduler.h"

namespace runtime = ::litekernel::ai::runtime;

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

  TEST_CASE("a throwing request gives back its slot") {
    auto& host = freshHost();
    auto job = jobWithScope();
    job->on_execute = [] { throw std::runtime_error("backend failed"); };

    CHECK_THROWS(host.scheduler().executeSync(job));

    CHECK(host.governor().activeCount() == 0);
  }

  TEST_CASE("cancelling a SyncInferenceJob cancels its scope") {
    runtime::SyncInferenceJob job;
    auto scope = runtime::CancellationScope::create("request");
    job.setCancellation(scope);

    job.cancel();

    CHECK(scope->isCancelled());
  }
}
