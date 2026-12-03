#include <doctest/doctest.h>

#include <atomic>
#include <chrono>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#include "ai/runtime/governance/ResourceGovernor.h"
#include "ai/runtime/host/RuntimeHost.h"
#include "ai/runtime/scheduler/GlobalInferenceScheduler.h"

namespace runtime = ::edgekernel::ai::runtime;

class FakeJob : public runtime::IInferenceJob {
 public:
  explicit FakeJob(std::function<void()> fn) : fn_(std::move(fn)) {}
  void execute() override { fn_(); }
  void cancel() override { cancelled_ = true; }
  bool was_cancelled() const { return cancelled_; }

 private:
  std::function<void()> fn_;
  std::atomic<bool> cancelled_{false};
};

TEST_SUITE("ai::runtime::GlobalInferenceScheduler") {
  TEST_CASE("Jobs at same QoS execute in FIFO order") {
    runtime::RuntimeHost::instance().resetForTest();
    auto& scheduler = runtime::RuntimeHost::instance().scheduler();

    std::vector<int> execution_order;
    std::mutex m;
    auto make_job = [&](int id, runtime::SchedulerPriorityTier qos =
                                    runtime::SchedulerPriorityTier::NORMAL) {
      auto job = std::make_shared<FakeJob>([&execution_order, &m, id]() {
        std::lock_guard<std::mutex> lock(m);
        execution_order.push_back(id);
      });
      job->setQoS(qos);
      return job;
    };

    scheduler.submit(make_job(1));
    scheduler.submit(make_job(2));
    scheduler.submit(make_job(3));

    for (int i = 0; i < 20; ++i) {
      {
        std::lock_guard<std::mutex> lock(m);
        if (execution_order.size() >= 3) break;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }

    std::vector<int> got;
    {
      std::lock_guard<std::mutex> lock(m);
      got = execution_order;
    }
    REQUIRE(got.size() == 3);
    CHECK(got[0] == 1);
    CHECK(got[1] == 2);
    CHECK(got[2] == 3);
  }

  TEST_CASE("INTERACTIVE jobs are prioritised over BACKGROUND jobs") {
    runtime::RuntimeHost::instance().resetForTest();
    auto& scheduler = runtime::RuntimeHost::instance().scheduler();
    auto& admission = runtime::RuntimeHost::instance().governor();

    // Pin the worker so we can queue multiple jobs before any executes.
    std::atomic<bool> hold_worker{true};
    auto gate_job = std::make_shared<FakeJob>([&]() {
      while (hold_worker) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
      }
    });
    gate_job->setQoS(runtime::SchedulerPriorityTier::NORMAL);
    scheduler.submit(gate_job);

    for (int i = 0; i < 100 && admission.activeCount() == 0; ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    std::vector<int> order;
    std::mutex m;
    auto make_ordered = [&](int id, runtime::SchedulerPriorityTier qos) {
      auto job = std::make_shared<FakeJob>([&, id]() {
        std::lock_guard<std::mutex> lock(m);
        order.push_back(id);
      });
      job->setQoS(qos);
      return job;
    };

    // Submit BACKGROUND first, then REALTIME — REALTIME should run first.
    scheduler.submit(
        make_ordered(10, runtime::SchedulerPriorityTier::BACKGROUND));
    scheduler.submit(
        make_ordered(20, runtime::SchedulerPriorityTier::REALTIME));

    hold_worker = false;

    for (int i = 0; i < 40; ++i) {
      {
        std::lock_guard<std::mutex> lock(m);
        if (order.size() >= 2) break;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }

    std::vector<int> got;
    {
      std::lock_guard<std::mutex> lock(m);
      got = order;
    }
    REQUIRE(got.size() == 2);
    CHECK(got[0] == 20);  // REALTIME ran before BACKGROUND
    CHECK(got[1] == 10);
  }

  TEST_CASE("Admission control limits queue depth") {
    runtime::RuntimeHost::instance().resetForTest();
    auto& scheduler = runtime::RuntimeHost::instance().scheduler();
    auto& admission = runtime::RuntimeHost::instance().governor();

    admission.setMaxQueueDepth(1);

    std::atomic<bool> hold_worker{true};
    auto long_job = std::make_shared<FakeJob>([&]() {
      while (hold_worker) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
      }
    });

    CHECK(scheduler.submit(long_job));

    // Wait for it to become active with timeout
    for (int i = 0; i < 100 && admission.activeCount() == 0; ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    CHECK(admission.activeCount() == 1);

    auto queued_job = std::make_shared<FakeJob>([]() {});
    CHECK(scheduler.submit(queued_job));
    CHECK(admission.queuedCount() == 1);

    auto rejected_job = std::make_shared<FakeJob>([]() {});
    CHECK_FALSE(scheduler.submit(rejected_job));
    CHECK(admission.queuedCount() == 1);

    hold_worker = false;
    // The held job reads hold_worker: let it finish before this frame goes
    // away.
    for (int i = 0; i < 500 && (admission.activeCount() != 0 ||
                                admission.queuedCount() != 0);
         ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    CHECK(admission.activeCount() == 0);
    admission.setMaxQueueDepth(10);  // Reset
  }

  TEST_CASE("cancelAll correctly releases admission slots for queued jobs") {
    runtime::RuntimeHost::instance().resetForTest();
    auto& scheduler = runtime::RuntimeHost::instance().scheduler();
    auto& admission = runtime::RuntimeHost::instance().governor();

    admission.setMaxQueueDepth(5);

    std::atomic<bool> hold_worker{true};
    auto long_job = std::make_shared<FakeJob>([&]() {
      while (hold_worker) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
      }
    });

    scheduler.submit(long_job);
    for (int i = 0; i < 100 && admission.activeCount() == 0; ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    scheduler.submit(std::make_shared<FakeJob>([]() {}));
    scheduler.submit(std::make_shared<FakeJob>([]() {}));
    scheduler.submit(std::make_shared<FakeJob>([]() {}));

    CHECK(admission.queuedCount() == 3);
    CHECK(admission.activeCount() == 1);

    scheduler.cancelAll();

    CHECK(admission.queuedCount() == 0);
    hold_worker = false;

    for (int i = 0; i < 100 && admission.activeCount() > 0; ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    CHECK(admission.activeCount() == 0);
  }

  TEST_CASE("Jobs transition through lifecycle states") {
    runtime::RuntimeHost::instance().resetForTest();
    auto& scheduler = runtime::RuntimeHost::instance().scheduler();

    std::atomic<bool> hold_worker{true};
    auto job = std::make_shared<FakeJob>([&]() {
      while (hold_worker) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
      }
    });

    CHECK(static_cast<int>(job->state()) ==
          static_cast<int>(runtime::RequestState::CREATED));

    scheduler.submit(job);

    // Wait for it to be active with timeout
    for (int i = 0; i < 100 && job->state() != runtime::RequestState::PREFILL;
         ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    CHECK(static_cast<int>(job->state()) ==
          static_cast<int>(runtime::RequestState::PREFILL));

    hold_worker = false;
    for (int i = 0; i < 100 && job->state() != runtime::RequestState::COMPLETED;
         ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    CHECK(static_cast<int>(job->state()) ==
          static_cast<int>(runtime::RequestState::COMPLETED));
  }

  TEST_CASE("Streaming jobs transition through DECODE/STREAMING") {
    runtime::RuntimeHost::instance().resetForTest();
    auto& scheduler = runtime::RuntimeHost::instance().scheduler();

    struct MockStreamingJob : public runtime::IInferenceJob {
      void execute() override {
        setState(runtime::RequestState::STREAMING);
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        setState(runtime::RequestState::DECODE);
      }
      void cancel() override {}
    };

    auto job = std::make_shared<MockStreamingJob>();
    scheduler.submit(job);

    bool reached_streaming = false;

    for (int i = 0; i < 200; ++i) {
      auto s = job->state();
      if (s == runtime::RequestState::STREAMING) reached_streaming = true;
      if (s == runtime::RequestState::COMPLETED) break;
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }

    CHECK(reached_streaming);

    for (int i = 0; i < 100 && job->state() != runtime::RequestState::COMPLETED;
         ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    CHECK(static_cast<int>(job->state()) ==
          static_cast<int>(runtime::RequestState::COMPLETED));
  }

  TEST_CASE("FAILED state is not overwritten by worker loop") {
    runtime::RuntimeHost::instance().resetForTest();
    auto& scheduler = runtime::RuntimeHost::instance().scheduler();

    struct failing_job_impl : public FakeJob {
      using FakeJob::FakeJob;
      void execute() override { setState(runtime::RequestState::FAILED); }
    };

    auto job = std::make_shared<failing_job_impl>([]() {});
    scheduler.submit(job);

    for (int i = 0; i < 100 && job->state() != runtime::RequestState::FAILED;
         ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    CHECK(static_cast<int>(job->state()) ==
          static_cast<int>(runtime::RequestState::FAILED));
  }
}
