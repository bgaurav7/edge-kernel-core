// Cancellation: a cancelled session stays usable, callbacks are not lost,
// finished requests leave nothing behind and no listener code runs under a
// lock.

#include <doctest/doctest.h>

#include <atomic>
#include <chrono>
#include <functional>
#include <future>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "ai/runtime/cancellation/CancellationScope.h"
#include "ai/runtime/connector/InferenceSubmission.h"
#include "ai/runtime/governance/ResourceGovernor.h"
#include "ai/runtime/host/RuntimeHost.h"
#include "ai/runtime/scheduler/GlobalInferenceScheduler.h"
#include "ai/runtime/sessions/SessionCoordinator.h"

namespace runtime = ::edgekernel::ai::runtime;
using namespace std::chrono_literals;

namespace {

struct ProbeJob : runtime::IInferenceJob {
  std::promise<void> ran;
  std::function<void()> on_execute;
  std::function<void()> on_cancel;
  std::atomic<int> cancels{0};

  void execute() override {
    if (on_execute) on_execute();
    ran.set_value();
  }
  void cancel() override {
    ++cancels;
    if (on_cancel) on_cancel();
  }
};

// Submits a job for the session and reports whether the worker ran it.
bool runsInSession(const std::string& session_id) {
  auto job = std::make_shared<ProbeJob>();
  auto ran = job->ran.get_future();
  runtime::InferenceSubmission::submitStreaming(job, session_id, nullptr);
  return ran.wait_for(1s) == std::future_status::ready;
}

// True when `call` finishes on another thread, i.e. the lock it needs is free.
bool completesElsewhere(std::function<void()> call) {
  auto done = std::make_shared<std::promise<void>>();
  auto finished = done->get_future();
  std::thread([done, call = std::move(call)] {
    call();
    done->set_value();
  }).detach();
  return finished.wait_for(500ms) == std::future_status::ready;
}

runtime::RuntimeHost& freshHost() {
  auto& host = runtime::RuntimeHost::instance();
  host.resetForTest();
  return host;
}

}  // namespace

TEST_SUITE("ai::runtime cancellation") {
  TEST_CASE("a session accepts new requests after it was cancelled") {
    auto& sessions = freshHost().sessions();
    const auto id = sessions.createSession("model");

    sessions.cancelSession(id);

    CHECK(runsInSession(id));
  }

  TEST_CASE("sessions of a cancelled agent scope accept new requests") {
    auto& sessions = freshHost().sessions();
    const auto agent = sessions.getOrCreateAgentScope("agent");
    const auto id = sessions.createSession(
        "model", runtime::SchedulerPriorityTier::NORMAL, agent);

    sessions.cancelAgentScope("agent");

    CHECK(agent->isCancelled());
    CHECK(runsInSession(id));
  }

  TEST_CASE("an agent scope can be cancelled again after new work") {
    auto& sessions = freshHost().sessions();
    const auto id =
        sessions.createSession("model", runtime::SchedulerPriorityTier::NORMAL,
                               sessions.getOrCreateAgentScope("agent"));
    sessions.cancelAgentScope("agent");
    const auto current = sessions.getOrCreateAgentScope("agent");

    sessions.cancelAgentScope("agent");

    CHECK(current->isCancelled());
    CHECK(runsInSession(id));
  }

  TEST_CASE("cancelling one agent scope leaves another agent's jobs alone") {
    auto& host = freshHost();
    auto& sessions = host.sessions();
    const auto idA =
        sessions.createSession("model", runtime::SchedulerPriorityTier::NORMAL,
                               sessions.getOrCreateAgentScope("a"));
    const auto idB =
        sessions.createSession("model", runtime::SchedulerPriorityTier::NORMAL,
                               sessions.getOrCreateAgentScope("b"));

    std::promise<void> release;
    auto gate = std::make_shared<ProbeJob>();
    gate->on_execute = [released = release.get_future().share()] {
      released.wait();
    };
    REQUIRE(host.scheduler().submit(gate));
    for (int i = 0; i < 500 && host.governor().activeCount() == 0; ++i) {
      std::this_thread::sleep_for(10ms);
    }
    REQUIRE(host.governor().activeCount() == 1);

    auto jobA = std::make_shared<ProbeJob>();
    auto ranA = jobA->ran.get_future();
    REQUIRE(runtime::InferenceSubmission::submitStreaming(jobA, idA, nullptr));
    auto jobB = std::make_shared<ProbeJob>();
    auto ranB = jobB->ran.get_future();
    REQUIRE(runtime::InferenceSubmission::submitStreaming(jobB, idB, nullptr));
    for (int i = 0; i < 500 && host.scheduler().totalQueued() != 2; ++i) {
      std::this_thread::sleep_for(10ms);
    }
    REQUIRE(host.scheduler().totalQueued() == 2);

    sessions.cancelAgentScope("a");

    for (int i = 0; i < 500 && jobA->cancels.load() == 0; ++i) {
      std::this_thread::sleep_for(10ms);
    }
    CHECK(jobA->cancels.load() >= 1);
    CHECK(jobB->cancels.load() == 0);

    release.set_value();
    CHECK(ranB.wait_for(5s) == std::future_status::ready);
    CHECK(ranA.wait_for(0s) == std::future_status::timeout);
    CHECK(jobB->cancels.load() == 0);
  }

  TEST_CASE("cancelling unknown scopes and sessions leaves queued jobs alone") {
    auto& host = freshHost();
    auto& sessions = host.sessions();
    const auto id = sessions.createSession("model");

    std::promise<void> release;
    auto gate = std::make_shared<ProbeJob>();
    gate->on_execute = [released = release.get_future().share()] {
      released.wait();
    };
    REQUIRE(host.scheduler().submit(gate));
    for (int i = 0; i < 500 && host.governor().activeCount() == 0; ++i) {
      std::this_thread::sleep_for(10ms);
    }
    REQUIRE(host.governor().activeCount() == 1);

    auto job = std::make_shared<ProbeJob>();
    auto ran = job->ran.get_future();
    REQUIRE(runtime::InferenceSubmission::submitStreaming(job, id, nullptr));

    sessions.cancelAgentScope("no-such-agent");
    sessions.cancelSession("sess_does_not_exist");

    CHECK(job->cancels.load() == 0);
    CHECK(sessions.getSession(id) != nullptr);

    release.set_value();
    CHECK(ran.wait_for(5s) == std::future_status::ready);
    CHECK(job->cancels.load() == 0);
  }

  TEST_CASE("a scope created under a cancelled parent is cancelled") {
    auto parent = runtime::CancellationScope::create("parent");
    parent->cancel();
    std::shared_ptr<runtime::CancellationScope> child =
        runtime::CancellationScope::create("child", parent);
    parent.reset();

    CHECK(child->isCancelled());
  }

  TEST_CASE("a parent does not keep finished child scopes alive") {
    auto parent = runtime::CancellationScope::create("parent");
    std::weak_ptr<runtime::CancellationScope> finished =
        runtime::CancellationScope::create("child", parent);

    CHECK(finished.expired());
  }

  TEST_CASE("a callback registered while cancel runs is still called") {
    constexpr int kRounds = 3000;
    std::atomic<int> called{0};
    for (int i = 0; i < kRounds; ++i) {
      auto scope = runtime::CancellationScope::create("race");
      std::atomic<bool> go{false};
      std::thread canceller([&] {
        while (!go) {
        }
        scope->cancel();
      });
      go = true;
      scope->onCancelled([&] { ++called; });
      canceller.join();
    }

    CHECK(called.load() == kRounds);
  }

  TEST_CASE(
      "destroying a session does not run cancel handlers under its lock") {
    auto& host = freshHost();
    const auto id = host.sessions().createSession("model");
    std::promise<void> release;
    auto gate = std::make_shared<ProbeJob>();
    gate->on_execute = [released = release.get_future().share()] {
      released.wait();
    };
    host.scheduler().submit(gate);
    auto job = std::make_shared<ProbeJob>();
    // cancel() also runs later on the worker, after this test body has
    // returned, so the result must outlive the stack frame.
    auto lock_free = std::make_shared<std::atomic<bool>>(false);
    job->on_cancel = [lock_free, &host] {
      if (completesElsewhere(
              [&host] { host.sessions().activeSessionCount(); })) {
        *lock_free = true;
      }
    };
    runtime::InferenceSubmission::submitStreaming(job, id, nullptr);

    host.sessions().destroySession(id);
    release.set_value();

    CHECK(job->cancels.load() > 0);
    CHECK(lock_free->load());
  }

  TEST_CASE(
      "a job cancelled before submit is told outside the scheduler lock") {
    auto& host = freshHost();
    auto scope = runtime::CancellationScope::create("done");
    scope->cancel();
    auto job = std::make_shared<ProbeJob>();
    auto locked_out = std::make_shared<std::atomic<bool>>(false);
    job->on_cancel = [locked_out, &host] {
      if (!completesElsewhere([&host] { host.scheduler().totalQueued(); })) {
        *locked_out = true;
      }
    };
    job->setCancellation(scope);

    host.scheduler().submit(job);
    for (int i = 0; i < 500 && job->cancels.load() == 0; ++i) {
      std::this_thread::sleep_for(10ms);
    }

    CHECK(job->cancels.load() > 0);
    CHECK_FALSE(locked_out->load());
  }
}
