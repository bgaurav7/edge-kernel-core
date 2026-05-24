#include <doctest/doctest.h>
#include <chrono>
#include <thread>
#include <memory>

#include "ai/runtime/cancellation/CancellationScope.h"
#include "ai/runtime/governance/ResourceGovernor.h"
#include "ai/runtime/governance/MemoryBudgetManager.h"
#include "ai/runtime/governance/ThermalGovernor.h"
#include "ai/runtime/governance/AdmissionController.h"
#include "ai/runtime/telemetry/TelemetryManager.h"
#include "ai/runtime/telemetry/RuntimeTelemetryIds.h"
#include "ai/runtime/telemetry/DiagnosticsProvider.h"
#include "ai/runtime/host/RuntimeHost.h"
#include "ai/runtime/scheduler/GlobalInferenceScheduler.h"
#include "ai/runtime/interfaces/BackendInterfaces.h"

namespace runtime = ::cortexkernel::ai::runtime;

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
    mem->trackAllocation(runtime::MemoryCategory::MODEL_WEIGHTS, 80); // 80% -> HIGH
    
    runtime::ThermalSnapshot snapshot;
    snapshot.state = runtime::ThermalState::NOMINAL;
    thermal->update(snapshot);

    runtime::ResourceGovernor governor(std::move(mem), std::move(thermal));
    
    CHECK(static_cast<int>(governor.get_pressure_state()) == static_cast<int>(runtime::RuntimePressure::high));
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
    CHECK(static_cast<int>(governor.get_pressure_state()) == static_cast<int>(runtime::RuntimePressure::high));
    CHECK(governor.should_slowdown_execution());
    
    // 0.98 headroom -> CRITICAL pressure
    snapshot.headroom = 0.98f;
    governor.thermal().update(snapshot);
    CHECK(static_cast<int>(governor.get_pressure_state()) == static_cast<int>(runtime::RuntimePressure::critical));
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

  TEST_CASE("AdmissionController consults governor for rejection") {
    runtime::RuntimeHost::instance().resetForTest();
    auto& governor = runtime::RuntimeHost::instance().governor();
    auto& admission = runtime::RuntimeHost::instance().admission();
    
    // 1. Nominal state -> Admitted
    CHECK(admission.admitRequest());
    admission.rollbackAdmit();

    // 2. Critical pressure -> Rejected
    governor.memory().setLimit(100);
    governor.memory().trackAllocation(runtime::MemoryCategory::MODEL_WEIGHTS, 95); // 95% -> CRITICAL
    
    CHECK_FALSE(admission.admitRequest());
  }

  TEST_CASE("AdmissionController rejects at thermal CRITICAL") {
    runtime::RuntimeHost::instance().resetForTest();
    auto& governor = runtime::RuntimeHost::instance().governor();
    auto& admission = runtime::RuntimeHost::instance().admission();

    runtime::ThermalSnapshot snapshot;
    snapshot.state = runtime::ThermalState::CRITICAL;
    governor.thermal().update(snapshot);
    
    CHECK_FALSE(admission.admitRequest());
    
    snapshot.state = runtime::ThermalState::NOMINAL;
    governor.thermal().update(snapshot);
    CHECK(admission.admitRequest());
  }

  TEST_CASE("DiagnosticsProvider stores trace events") {
    runtime::RuntimeHost::instance().resetForTest();
    auto& diagnostics = runtime::RuntimeHost::instance().diagnostics();
    diagnostics.log_event("event.1", "meta.1");
    diagnostics.log_event("event.2");

    auto events = diagnostics.get_recent_events();
    REQUIRE(events.size() >= 2);
    CHECK(events[events.size()-2].name == "event.1");
    CHECK(events[events.size()-1].name == "event.2");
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
}
