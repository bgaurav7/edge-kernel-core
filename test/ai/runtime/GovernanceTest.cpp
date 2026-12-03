#include <doctest/doctest.h>

#include <atomic>
#include <chrono>
#include <memory>
#include <thread>

#include "ai/runtime/cancellation/CancellationScope.h"
#include "ai/runtime/governance/DeviceConstraints.h"
#include "ai/runtime/governance/MemoryBudgetManager.h"
#include "ai/runtime/governance/ResourceGovernor.h"
#include "ai/runtime/governance/ThermalGovernor.h"
#include "ai/runtime/host/RuntimeHost.h"
#include "ai/runtime/interfaces/BackendInterfaces.h"
#include "ai/runtime/scheduler/GlobalInferenceScheduler.h"
#include "ai/runtime/telemetry/DiagnosticsProvider.h"
#include "ai/runtime/telemetry/RuntimeTelemetryIds.h"
#include "ai/runtime/telemetry/TelemetryManager.h"

namespace runtime = ::edgekernel::ai::runtime;

TEST_SUITE("ai::runtime::Governance") {
  TEST_CASE("Hierarchical cancellation propagates to children") {
    auto parent = runtime::CancellationScope::create("parent");
    auto child = runtime::CancellationScope::create("child", parent);
    auto grandchild = runtime::CancellationScope::create("grandchild", child);

    CHECK_FALSE(parent->isCancelled());
    CHECK_FALSE(child->isCancelled());
    CHECK_FALSE(grandchild->isCancelled());

    parent->cancel();

    CHECK(parent->isCancelled());
    CHECK(child->isCancelled());
    CHECK(grandchild->isCancelled());
  }

  TEST_CASE("Cancellation callbacks fire immediately if already cancelled") {
    auto scope = runtime::CancellationScope::create("test");
    scope->cancel();

    bool fired = false;
    scope->onCancelled([&]() { fired = true; });
    CHECK(fired);
  }

  TEST_CASE("ResourceGovernor aggregates pressure state") {
    auto mem = std::make_unique<runtime::MemoryBudgetManager>();
    auto thermal = std::make_unique<runtime::ThermalGovernor>();

    mem->setLimit(100);
    mem->trackAllocation(runtime::MemoryCategory::MODEL_WEIGHTS,
                         80);  // 80% -> HIGH

    runtime::ThermalSnapshot snapshot;
    snapshot.state = runtime::ThermalState::NOMINAL;
    thermal->update(snapshot);

    runtime::ResourceGovernor governor(std::move(mem), std::move(thermal));

    CHECK(static_cast<int>(governor.get_pressure_state()) ==
          static_cast<int>(runtime::RuntimePressure::high));
    CHECK(governor.should_slowdown_execution());
    CHECK(governor.should_admit_request());
  }

  TEST_CASE("Thermal headroom escalates pressure") {
    runtime::RuntimeHost::instance().resetForTest();
    auto& governor = runtime::RuntimeHost::instance().governor();

    runtime::ThermalSnapshot snapshot;
    snapshot.state = runtime::ThermalState::NOMINAL;
    snapshot.headroom = 0.9f;
    snapshot.headroom_valid = true;

    governor.thermal().update(snapshot);

    // 0.9 headroom -> HIGH pressure (even if state is NOMINAL)
    CHECK(static_cast<int>(governor.get_pressure_state()) ==
          static_cast<int>(runtime::RuntimePressure::high));
    CHECK(governor.should_slowdown_execution());

    // 0.98 headroom -> CRITICAL pressure
    snapshot.headroom = 0.98f;
    governor.thermal().update(snapshot);
    CHECK(static_cast<int>(governor.get_pressure_state()) ==
          static_cast<int>(runtime::RuntimePressure::critical));
    CHECK_FALSE(governor.should_admit_request());
  }

  TEST_CASE("TelemetryManager records metrics") {
    runtime::TelemetryManager telemetry;
    telemetry.record_counter("test.counter", 5.0);
    telemetry.record_gauge("test.gauge", 42.0);
    telemetry.record_ttft(std::chrono::milliseconds(150));

    auto snapshot = telemetry.get_snapshot();
    CHECK(snapshot["test.counter"] == 5.0);
    CHECK(snapshot["test.gauge"] == 42.0);
    CHECK(snapshot[runtime::telemetry::metric::kInferenceTtftMs] == 150.0);
  }

  TEST_CASE("ResourceGovernor admission rejects under critical pressure") {
    runtime::RuntimeHost::instance().resetForTest();
    auto& governor = runtime::RuntimeHost::instance().governor();

    // Nominal state -> Admitted
    CHECK(governor.admitRequest());
    governor.rollbackAdmit();

    // Critical memory pressure -> Rejected
    governor.memory().setLimit(100);
    governor.memory().trackAllocation(runtime::MemoryCategory::KV_CACHE, 95);

    CHECK_FALSE(governor.admitRequest());
  }

  TEST_CASE("ResourceGovernor admission rejects at thermal CRITICAL") {
    runtime::RuntimeHost::instance().resetForTest();
    auto& governor = runtime::RuntimeHost::instance().governor();

    runtime::ThermalSnapshot snapshot;
    snapshot.state = runtime::ThermalState::CRITICAL;
    governor.thermal().update(snapshot);
    CHECK_FALSE(governor.admitRequest());

    snapshot.state = runtime::ThermalState::NOMINAL;
    governor.thermal().update(snapshot);
    CHECK(governor.admitRequest());
    governor.rollbackAdmit();
  }

  TEST_CASE("DiagnosticsProvider stores trace events") {
    runtime::RuntimeHost::instance().resetForTest();
    auto& diagnostics = runtime::RuntimeHost::instance().diagnostics();
    diagnostics.log_event("event.1", {{"detail", "meta.1"}});
    diagnostics.log_event("event.2");

    auto events = diagnostics.get_recent_events();
    REQUIRE(events.size() >= 2);
    CHECK(events[events.size() - 2].name == "event.1");
    CHECK(events[events.size() - 1].name == "event.2");
  }

  TEST_CASE("configureDeviceConstraints: LOW_END caps memory and queue depth") {
    runtime::RuntimeHost::instance().resetForTest();
    auto& governor = runtime::RuntimeHost::instance().governor();
    auto& admission = runtime::RuntimeHost::instance().governor();

    runtime::DeviceConstraints low_end;
    low_end.device_class = runtime::DeviceConstraints::DeviceClass::LOW_END;
    runtime::RuntimeHost::instance().configureDeviceConstraints(low_end);

    // LOW_END default: 512 MB limit, queue depth 4.
    // Fill 80% of 512 MB to verify the limit was actually set.
    const size_t kLimit = 512UL * 1024 * 1024;
    governor.memory().trackAllocation(runtime::MemoryCategory::MODEL_WEIGHTS,
                                      static_cast<size_t>(kLimit * 0.85));

    // 85% of 512 MB → HIGH or CRITICAL pressure
    auto pressure = governor.get_pressure_state();
    CHECK(static_cast<int>(pressure) >=
          static_cast<int>(runtime::RuntimePressure::high));

    // Queue depth should reject the 5th entry.
    // Reset memory so admission isn't blocked by pressure.
    governor.memory().trackDeallocation(runtime::MemoryCategory::MODEL_WEIGHTS,
                                        static_cast<size_t>(kLimit * 0.85));

    int admitted = 0;
    for (int i = 0; i < 6; ++i) {
      if (admission.admitRequest()) ++admitted;
    }
    CHECK(admitted <= 4);
    for (int i = 0; i < admitted; ++i) {
      admission.releaseRequest(false);
    }
  }

  TEST_CASE(
      "configureDeviceConstraints: HIGH_END raises memory limit and queue "
      "depth") {
    runtime::RuntimeHost::instance().resetForTest();
    auto& governor = runtime::RuntimeHost::instance().governor();
    auto& admission = runtime::RuntimeHost::instance().governor();

    runtime::DeviceConstraints high_end;
    high_end.device_class = runtime::DeviceConstraints::DeviceClass::HIGH_END;
    runtime::RuntimeHost::instance().configureDeviceConstraints(high_end);

    // HIGH_END default: 8 GB. Allocate 1 GB (12.5%) → should still be NORMAL.
    const size_t k1GB = 1UL * 1024 * 1024 * 1024;
    governor.memory().trackAllocation(runtime::MemoryCategory::MODEL_WEIGHTS,
                                      k1GB);
    CHECK(static_cast<int>(governor.get_pressure_state()) ==
          static_cast<int>(runtime::RuntimePressure::normal));
    governor.memory().trackDeallocation(runtime::MemoryCategory::MODEL_WEIGHTS,
                                        k1GB);

    // Queue depth 20: should be able to admit 20 requests.
    int admitted = 0;
    for (int i = 0; i < 21; ++i) {
      if (admission.admitRequest()) ++admitted;
    }
    CHECK(admitted == 20);
    for (int i = 0; i < admitted; ++i) {
      admission.releaseRequest(false);
    }
  }

  TEST_CASE(
      "configureDeviceConstraints: explicit values override device class "
      "defaults") {
    runtime::RuntimeHost::instance().resetForTest();
    auto& admission = runtime::RuntimeHost::instance().governor();

    runtime::DeviceConstraints custom;
    custom.device_class = runtime::DeviceConstraints::DeviceClass::MID_RANGE;
    custom.memory_budget_bytes = 256UL * 1024 * 1024;  // 256 MB explicit
    custom.max_queue_depth = 2;
    runtime::RuntimeHost::instance().configureDeviceConstraints(custom);

    int admitted = 0;
    for (int i = 0; i < 4; ++i) {
      if (admission.admitRequest()) ++admitted;
    }
    CHECK(admitted == 2);
    for (int i = 0; i < admitted; ++i) {
      admission.releaseRequest(false);
    }
  }

  TEST_CASE("CancellationScope cancel() triggers job cancel()") {
    runtime::RuntimeHost::instance().resetForTest();
    auto& scheduler = runtime::RuntimeHost::instance().scheduler();

    struct MockJob : public runtime::IInferenceJob {
      std::atomic<bool> cancelled{false};
      void execute() override {}
      void cancel() override { cancelled = true; }
    };

    auto job = std::make_shared<MockJob>();
    auto scope = runtime::CancellationScope::create("test");
    job->setCancellation(scope);

    scheduler.submit(job);
    scope->cancel();

    CHECK(job->cancelled);
  }

  TEST_CASE("MemoryBudgetManager limit 0 means no limit") {
    runtime::MemoryBudgetManager mgr;
    mgr.setLimit(0);
    mgr.trackAllocation(runtime::MemoryCategory::KV_CACHE,
                        std::size_t{1024} * 1024);
    mgr.trackAllocation(runtime::MemoryCategory::MODEL_WEIGHTS,
                        std::size_t{1024} * 1024);
    CHECK(mgr.getPressureState() == runtime::MemoryPressure::NORMAL);
    CHECK(mgr.getOperationalPressureState() == runtime::MemoryPressure::NORMAL);
  }

  TEST_CASE("ResourceGovernor scheduler pressure follows queue depth") {
    // Default depth 10 -> threshold 5: queued 5 is normal, queued 6 is high.
    {
      auto mem = std::make_unique<runtime::MemoryBudgetManager>();
      auto thermal = std::make_unique<runtime::ThermalGovernor>();
      runtime::ResourceGovernor governor(std::move(mem), std::move(thermal));
      for (int i = 0; i < 5; ++i) CHECK(governor.admitRequest());
      CHECK(governor.get_pressure_state() == runtime::RuntimePressure::normal);
      CHECK(governor.admitRequest());
      CHECK(governor.get_pressure_state() == runtime::RuntimePressure::high);
    }

    // Depth 4 -> threshold 2: queued 2 is normal, queued 3 is high.
    {
      auto mem = std::make_unique<runtime::MemoryBudgetManager>();
      auto thermal = std::make_unique<runtime::ThermalGovernor>();
      runtime::ResourceGovernor governor(std::move(mem), std::move(thermal));
      governor.setMaxQueueDepth(4);
      for (int i = 0; i < 2; ++i) CHECK(governor.admitRequest());
      CHECK(governor.get_pressure_state() == runtime::RuntimePressure::normal);
      CHECK(governor.admitRequest());
      CHECK(governor.get_pressure_state() == runtime::RuntimePressure::high);
    }
  }

  TEST_CASE("ResourceGovernor setMaxQueueDepth clamps below 1 to 1") {
    auto mem = std::make_unique<runtime::MemoryBudgetManager>();
    auto thermal = std::make_unique<runtime::ThermalGovernor>();
    runtime::ResourceGovernor governor(std::move(mem), std::move(thermal));

    governor.setMaxQueueDepth(0);
    CHECK(governor.admitRequest());
    CHECK_FALSE(governor.admitRequest());
  }
}
