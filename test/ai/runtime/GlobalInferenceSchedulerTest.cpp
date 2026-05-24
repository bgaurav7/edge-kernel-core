#include <doctest/doctest.h>
#include <chrono>
#include <thread>
#include <vector>
#include <atomic>

#include "ai/runtime/scheduler/GlobalInferenceScheduler.h"
#include "ai/runtime/host/RuntimeHost.h"
#include "ai/runtime/governance/AdmissionController.h"

namespace runtime = ::cortexkernel::ai::runtime;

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
  TEST_CASE("Jobs execute in FIFO order") {
    runtime::RuntimeHost::instance().resetForTest();
    auto& scheduler = runtime::RuntimeHost::instance().scheduler();
    
    std::vector<int> execution_order;
    std::mutex m;
    auto make_job = [&](int id) {
      return std::make_shared<FakeJob>([&execution_order, &m, id]() {
        std::lock_guard<std::mutex> lock(m);
        execution_order.push_back(id);
      });
    };

    // Use a small sleep to ensure worker thread is ready or just submit
    scheduler.submit(make_job(1));
    scheduler.submit(make_job(2));
    scheduler.submit(make_job(3));

    // Wait for jobs to complete (rough sync for test)
    for (int i = 0; i < 10 && execution_order.size() < 3; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }

    REQUIRE(execution_order.size() == 3);
    CHECK(execution_order[0] == 1);
    CHECK(execution_order[1] == 2);
    CHECK(execution_order[2] == 3);
  }

  TEST_CASE("Admission control limits queue depth") {
    runtime::RuntimeHost::instance().resetForTest();
    auto& scheduler = runtime::RuntimeHost::instance().scheduler();
    auto& admission = runtime::RuntimeHost::instance().admission();
    
    admission.setMaxQueueDepth(1);
    
    std::atomic<int> start_count{0};
    std::atomic<bool> hold_worker{true};
    
    auto long_job = std::make_shared<FakeJob>([&]() {
        start_count++;
        while(hold_worker) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    });

    // 1. Submit first job (admitted, moves to active)
    CHECK(scheduler.submit(long_job));
    
    // Wait for it to become active
    for (int i = 0; i < 100 && admission.activeCount() == 0; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    CHECK(admission.activeCount() == 1);

    // 2. Submit second job (admitted, stays in queue)
    auto queued_job = std::make_shared<FakeJob>([](){});
    CHECK(scheduler.submit(queued_job));
    CHECK(admission.queuedCount() == 1);

    // 3. Submit third job (rejected, queue full)
    auto rejected_job = std::make_shared<FakeJob>([](){});
    CHECK_FALSE(scheduler.submit(rejected_job));
    CHECK(admission.queuedCount() == 1);

    // Teardown
    hold_worker = false;
    admission.setMaxQueueDepth(10); // Reset
  }

  TEST_CASE("cancelAll correctly releases admission slots for queued jobs") {
    runtime::RuntimeHost::instance().resetForTest();
    auto& scheduler = runtime::RuntimeHost::instance().scheduler();
    auto& admission = runtime::RuntimeHost::instance().admission();
    
    admission.setMaxQueueDepth(5);
    
    std::atomic<bool> hold_worker{true};
    auto long_job = std::make_shared<FakeJob>([&]() {
        while(hold_worker) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    });

    // 1. Submit active job
    scheduler.submit(long_job);
    while(admission.activeCount() == 0) std::this_thread::sleep_for(std::chrono::milliseconds(10));

    // 2. Queue 3 jobs
    scheduler.submit(std::make_shared<FakeJob>([](){}));
    scheduler.submit(std::make_shared<FakeJob>([](){}));
    scheduler.submit(std::make_shared<FakeJob>([](){}));
    
    CHECK(admission.queuedCount() == 3);
    CHECK(admission.activeCount() == 1);

    // 3. Cancel all
    scheduler.cancelAll();
    
    // Queued jobs should be released immediately
    CHECK(admission.queuedCount() == 0);
    // Active job will be released by worker when it exits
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
        while(hold_worker) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    });

    CHECK(static_cast<int>(job->state()) == static_cast<int>(runtime::RequestState::CREATED));
    
    scheduler.submit(job);
    // Might be QUEUED or already PREFILL if worker picked it up
    int current_state = static_cast<int>(job->state());
    CHECK((current_state == static_cast<int>(runtime::RequestState::QUEUED) || 
           current_state == static_cast<int>(runtime::RequestState::PREFILL)));

    // Wait for it to be active
    while(job->state() != runtime::RequestState::PREFILL) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    hold_worker = false;
    while(static_cast<int>(job->state()) != static_cast<int>(runtime::RequestState::COMPLETED)) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    CHECK(static_cast<int>(job->state()) == static_cast<int>(runtime::RequestState::COMPLETED));
  }

  TEST_CASE("FAILED state is not overwritten by worker loop") {
    runtime::RuntimeHost::instance().resetForTest();
    auto& scheduler = runtime::RuntimeHost::instance().scheduler();
    
    struct failing_job_impl : public FakeJob {
        using FakeJob::FakeJob;
        void execute() override {
            setState(runtime::RequestState::FAILED);
        }
    };
    
    auto job = std::make_shared<failing_job_impl>([](){});
    scheduler.submit(job);
    
    while(static_cast<int>(job->state()) != static_cast<int>(runtime::RequestState::FAILED)) {
         std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    
    // Wait a bit more to ensure worker loop finished its post-execute logic
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    
    CHECK(static_cast<int>(job->state()) == static_cast<int>(runtime::RequestState::FAILED));
  }
}
