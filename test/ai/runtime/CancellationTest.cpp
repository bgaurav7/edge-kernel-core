// Cancellation: a cancelled session stays usable, callbacks are not lost,
// finished requests leave nothing behind and no listener code runs under a lock.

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
#include "ai/runtime/host/RuntimeHost.h"
#include "ai/runtime/scheduler/GlobalInferenceScheduler.h"
#include "ai/runtime/sessions/SessionCoordinator.h"

namespace runtime = ::litekernel::ai::runtime;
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
    const auto id = sessions.createSession(
        "model", runtime::SchedulerPriorityTier::NORMAL,
        sessions.getOrCreateAgentScope("agent"));
    sessions.cancelAgentScope("agent");
    const auto current = sessions.getOrCreateAgentScope("agent");

    sessions.cancelAgentScope("agent");

    CHECK(current->isCancelled());
    CHECK(runsInSession(id));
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

  TEST_CASE("destroying a session does not run cancel handlers under its lock") {
    auto& host = freshHost();
    const auto id = host.sessions().createSession("model");
    std::promise<void> release;
    auto gate = std::make_shared<ProbeJob>();
    gate->on_execute = [released = release.get_future().share()] {
      released.wait();
    };
    host.scheduler().submit(gate);
    auto job = std::make_shared<ProbeJob>();
    bool lock_free = false;
    job->on_cancel = [&] {
      lock_free = completesElsewhere(
          [&] { host.sessions().activeSessionCount(); });
    };
    runtime::InferenceSubmission::submitStreaming(job, id, nullptr);

    host.sessions().destroySession(id);
    release.set_value();

    CHECK(job->cancels.load() > 0);
    CHECK(lock_free);
  }

  TEST_CASE("a job cancelled before submit is told outside the scheduler lock") {
    auto& host = freshHost();
    auto scope = runtime::CancellationScope::create("done");
    scope->cancel();
    auto job = std::make_shared<ProbeJob>();
    std::atomic<bool> locked_out{false};
    job->on_cancel = [&] {
      if (!completesElsewhere([&] { host.scheduler().totalQueued(); })) {
        locked_out = true;
      }
    };
    job->setCancellation(scope);

    host.scheduler().submit(job);
    std::this_thread::sleep_for(100ms);

    CHECK(job->cancels.load() > 0);
    CHECK_FALSE(locked_out.load());
  }
}
