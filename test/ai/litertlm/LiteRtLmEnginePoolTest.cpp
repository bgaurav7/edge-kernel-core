#include <doctest/doctest.h>

// Pool unit tests require the internal C++ types.

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <thread>
#include <vector>

#include "LiteRtLmEngineLease.h"
#include "LiteRtLmEnginePool.h"
#include "testutil/LiteRtLmPoolTestHelpers.h"
#include "runtime/components/tokenizer.h"
#include "runtime/engine/engine.h"
#include "runtime/engine/engine_settings.h"

namespace {

namespace ai = ::cortexkernel::core::ai;
namespace litertlm = ::cortexkernel::litertlm;

// Minimal Engine stub for pool unit tests. Pool state-machine tests never call
// inference methods, so GetEngineSettings / GetTokenizer intentionally abort.
class MinimalFakeEngine final : public ::litert::lm::Engine {
 public:
  absl::StatusOr<std::unique_ptr<Session>> CreateSession(
      const ::litert::lm::SessionConfig&) override {
    return absl::UnimplementedError("MinimalFakeEngine");
  }
  const ::litert::lm::EngineSettings& GetEngineSettings() const override {
    std::terminate();  // must not be called in pool unit tests
  }
  const ::litert::lm::Tokenizer& GetTokenizer() const override {
    std::terminate();
  }
  absl::StatusOr<::litert::lm::AudioExecutorProperties>
  GetAudioExecutorProperties() const override {
    return absl::UnimplementedError("fake");
  }
  absl::StatusOr<::litert::lm::VisionExecutorProperties>
  GetVisionExecutorProperties() const override {
    return absl::UnimplementedError("fake");
  }
};

using Accel = ai::AiAccelerator;

// Factory that succeeds and increments a counter.
litertlm::LiteRtLmEnginePool::EngineCreator makeCountingFactory(
    std::atomic<int>& counter) {
  return litertlm::testutil::wrapEngineFactory(
      [&counter](const litertlm::EngineConfig&)
          -> absl::StatusOr<std::unique_ptr<::litert::lm::Engine>> {
        ++counter;
        return std::make_unique<MinimalFakeEngine>();
      });
}

litertlm::LiteRtLmEnginePool::EngineCreator makeFailFactory() {
  return litertlm::testutil::wrapEngineFactory(
      [](const litertlm::EngineConfig&)
          -> absl::StatusOr<std::unique_ptr<::litert::lm::Engine>> {
        return absl::NotFoundError("no model in unit test");
      });
}

litertlm::LiteRtLmEnginePool::EngineCreator makeSlowCountingFactory(
    std::atomic<int>& counter, std::chrono::milliseconds delay) {
  return litertlm::testutil::wrapEngineFactory(
      [&counter, delay](const litertlm::EngineConfig&)
          -> absl::StatusOr<std::unique_ptr<::litert::lm::Engine>> {
        std::this_thread::sleep_for(delay);
        ++counter;
        return std::make_unique<MinimalFakeEngine>();
      });
}

litertlm::LiteRtLmEngineKey cpuKey(const std::string& model) {
  return {model, Accel::CPU, false, false};
}

litertlm::EngineConfig cpuConfig(const std::string& model) {
  litertlm::EngineConfig cfg;
  cfg.modelPath = model;
  cfg.accelerator = Accel::CPU;
  return cfg;
}

}  // namespace

TEST_SUITE("LiteRtLmEnginePool") {
  TEST_CASE("load once — state transitions to LOADED, refCount=1") {
    std::atomic<int> createCount{0};
    litertlm::LiteRtLmEnginePool pool({.maxLoadedModels = 3},
                                      makeCountingFactory(createCount));
    auto key = cpuKey("model_a");

    auto lease = pool.acquireEngine(key, cpuConfig("model_a"));
    REQUIRE(lease.ok());
    CHECK(lease->valid());
    CHECK(pool.engineState(key) == litertlm::LiteRtLmEngineState::LOADED);
    CHECK(pool.engineRefCount(key) == 1);
    CHECK(createCount.load() == 1);
  }

  TEST_CASE("concurrent load — engine created exactly once") {
    std::atomic<int> createCount{0};
    litertlm::LiteRtLmEnginePool pool({.maxLoadedModels = 3},
                                      makeCountingFactory(createCount));
    auto key = cpuKey("model_a");
    auto cfg = cpuConfig("model_a");

    constexpr int kThreads = 10;
    std::vector<absl::StatusOr<litertlm::LiteRtLmEngineLease>> leases(kThreads);
    std::vector<std::thread> threads;
    threads.reserve(kThreads);
    for (int i = 0; i < kThreads; ++i) {
      threads.emplace_back(
          [&, i]() { leases[i] = pool.acquireEngine(key, cfg); });
    }
    for (auto& t : threads) t.join();

    CHECK(createCount.load() == 1);
    CHECK(pool.engineRefCount(key) == kThreads);
    for (int i = 0; i < kThreads; ++i) {
      REQUIRE(leases[i].ok());
    }
  }

  TEST_CASE("release all leases — state transitions to IDLE") {
    std::atomic<int> createCount{0};
    litertlm::LiteRtLmEnginePool pool({.maxLoadedModels = 3},
                                      makeCountingFactory(createCount));
    auto key = cpuKey("model_a");

    {
      auto lease = pool.acquireEngine(key, cpuConfig("model_a"));
      REQUIRE(lease.ok());
      CHECK(pool.engineState(key) == litertlm::LiteRtLmEngineState::LOADED);
    }  // lease destroyed here

    CHECK(pool.engineState(key) == litertlm::LiteRtLmEngineState::IDLE);
    CHECK(pool.engineRefCount(key) == 0);
  }

  TEST_CASE("re-acquire idle engine — no second load") {
    std::atomic<int> createCount{0};
    litertlm::LiteRtLmEnginePool pool({.maxLoadedModels = 3},
                                      makeCountingFactory(createCount));
    auto key = cpuKey("model_a");

    {
      auto lease = pool.acquireEngine(key, cpuConfig("model_a"));
    }
    CHECK(createCount.load() == 1);
    CHECK(pool.engineState(key) == litertlm::LiteRtLmEngineState::IDLE);

    auto lease2 = pool.acquireEngine(key, cpuConfig("model_a"));
    REQUIRE(lease2.ok());
    CHECK(createCount.load() == 1);  // no second creation
    CHECK(pool.engineState(key) == litertlm::LiteRtLmEngineState::LOADED);
    CHECK(pool.engineRefCount(key) == 1);
  }

  TEST_CASE("LRU eviction — oldest idle model evicted when pool at capacity") {
    std::atomic<int> createCount{0};
    litertlm::LiteRtLmEnginePool pool({.maxLoadedModels = 2},
                                      makeCountingFactory(createCount));
    auto keyA = cpuKey("model_a");
    auto keyB = cpuKey("model_b");
    auto keyC = cpuKey("model_c");

    {
      auto la = pool.acquireEngine(keyA, cpuConfig("model_a"));
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    {
      auto lb = pool.acquireEngine(keyB, cpuConfig("model_b"));
    }

    // A is older; requesting C should evict A.
    auto lc = pool.acquireEngine(keyC, cpuConfig("model_c"));
    REQUIRE(lc.ok());

    CHECK(pool.engineState(keyA) == litertlm::LiteRtLmEngineState::UNLOADED);
    CHECK(pool.engineState(keyB) == litertlm::LiteRtLmEngineState::IDLE);
    CHECK(pool.engineState(keyC) == litertlm::LiteRtLmEngineState::LOADED);
  }

  TEST_CASE(
      "deferred eviction — evict while in-flight completes on lease release") {
    std::atomic<int> createCount{0};
    litertlm::LiteRtLmEnginePool pool({.maxLoadedModels = 3},
                                      makeCountingFactory(createCount));
    auto key = cpuKey("model_a");

    auto leaseResult = pool.acquireEngine(key, cpuConfig("model_a"));
    REQUIRE(leaseResult.ok());
    auto lease = std::move(*leaseResult);
    CHECK(pool.engineState(key) == litertlm::LiteRtLmEngineState::LOADED);

    pool.evictEngine(key);
    CHECK(pool.engineState(key) ==
          litertlm::LiteRtLmEngineState::LOADED);  // not yet evicted

    lease = {};  // release lease — refCount → 0
    CHECK(pool.engineState(key) == litertlm::LiteRtLmEngineState::UNLOADED);
  }

  TEST_CASE("memory pressure — all idle engines evicted, loaded protected") {
    std::atomic<int> createCount{0};
    litertlm::LiteRtLmEnginePool pool({.maxLoadedModels = 3},
                                      makeCountingFactory(createCount));
    auto keyA = cpuKey("model_a");
    auto keyB = cpuKey("model_b");
    auto keyC = cpuKey("model_c");

    auto leaseA =
        pool.acquireEngine(keyA, cpuConfig("model_a"));  // LOADED — active
    {
      auto lb = pool.acquireEngine(keyB, cpuConfig("model_b"));
    }  // IDLE
    {
      auto lc = pool.acquireEngine(keyC, cpuConfig("model_c"));
    }  // IDLE

    pool.onMemoryPressure();

    CHECK(pool.engineState(keyA) == litertlm::LiteRtLmEngineState::LOADED);
    CHECK(pool.engineState(keyB) == litertlm::LiteRtLmEngineState::UNLOADED);
    CHECK(pool.engineState(keyC) == litertlm::LiteRtLmEngineState::UNLOADED);
  }

  TEST_CASE("missing model — returns error, pool state remains clean") {
    litertlm::LiteRtLmEnginePool pool({.maxLoadedModels = 3},
                                      makeFailFactory());
    auto key = cpuKey("/nonexistent/model.::cortexkernel::litertlm");

    auto lease = pool.acquireEngine(
        key, cpuConfig("/nonexistent/model.::cortexkernel::litertlm"));
    CHECK(!lease.ok());
    CHECK(pool.engineState(key) == litertlm::LiteRtLmEngineState::UNLOADED);
    CHECK(pool.loadedEngineKeys().empty());
  }

  TEST_CASE("different accelerators — separate engine entries") {
    std::atomic<int> createCount{0};
    litertlm::LiteRtLmEnginePool pool({.maxLoadedModels = 3},
                                      makeCountingFactory(createCount));

    litertlm::LiteRtLmEngineKey keyCpu{"model_a", Accel::CPU, false, false};
    litertlm::LiteRtLmEngineKey keyGpu{"model_a", Accel::GPU, false, false};
    litertlm::EngineConfig cfgCpu = cpuConfig("model_a");
    litertlm::EngineConfig cfgGpu;
    cfgGpu.modelPath = "model_a";
    cfgGpu.accelerator = Accel::GPU;

    auto leaseCpu = pool.acquireEngine(keyCpu, cfgCpu);
    auto leaseGpu = pool.acquireEngine(keyGpu, cfgGpu);

    REQUIRE(leaseCpu.ok());
    REQUIRE(leaseGpu.ok());
    CHECK(leaseCpu->engine() != leaseGpu->engine());
    CHECK(pool.loadedEngineKeys().size() == 2);
    CHECK(createCount.load() == 2);
  }

  TEST_CASE("pool at capacity all in use — returns ResourceExhausted") {
    std::atomic<int> createCount{0};
    litertlm::LiteRtLmEnginePool pool({.maxLoadedModels = 2},
                                      makeCountingFactory(createCount));

    auto la = pool.acquireEngine(cpuKey("model_a"), cpuConfig("model_a"));
    auto lb = pool.acquireEngine(cpuKey("model_b"), cpuConfig("model_b"));
    REQUIRE(la.ok());
    REQUIRE(lb.ok());

    // No idle engines to evict — should fail.
    auto lc = pool.acquireEngine(cpuKey("model_c"), cpuConfig("model_c"));
    CHECK(!lc.ok());
    CHECK(lc.status().code() == absl::StatusCode::kResourceExhausted);
  }

  TEST_CASE("preload hint — engine reaches idle without acquire") {
    std::atomic<int> createCount{0};
    litertlm::LiteRtLmEnginePool pool({.maxLoadedModels = 3},
                                      makeCountingFactory(createCount));
    auto key = cpuKey("model_a");

    pool.preloadEngine(key, cpuConfig("model_a"));

    // Busy-wait for at most 2 s until loading thread has finished.
    // Post-Fix-6: background thread transitions LOADING → LOAD_COMPLETING (not
    // IDLE) to prevent the LRU eviction race between lock release and
    // set_value(). IDLE is reached only after the first lease is released.
    auto deadline =
        std::chrono::steady_clock::now() + std::chrono::seconds(2);
    while (pool.engineState(key) == litertlm::LiteRtLmEngineState::LOADING &&
           std::chrono::steady_clock::now() < deadline) {
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    CHECK(pool.engineState(key) ==
          litertlm::LiteRtLmEngineState::LOAD_COMPLETING);

    // Subsequent acquire should not create another engine.
    auto lease = pool.acquireEngine(key, cpuConfig("model_a"));
    REQUIRE(lease.ok());
    CHECK(createCount.load() == 1);
  }

  // ── Gap tests: branches not covered by the 11 cases above ─────────────────

  TEST_CASE("1.1 evictEngine on IDLE — immediate UNLOADED, no deferral") {
    // Tests the case IDLE: branch in evictEngine() — immediate removal.
    // None of the existing tests call evictEngine() on an IDLE engine.
    std::atomic<int> createCount{0};
    litertlm::LiteRtLmEnginePool pool({.maxLoadedModels = 3},
                                      makeCountingFactory(createCount));
    auto key = cpuKey("model_a");

    {
      auto lease = pool.acquireEngine(key, cpuConfig("model_a"));
    }
    CHECK(pool.engineState(key) == litertlm::LiteRtLmEngineState::IDLE);

    pool.evictEngine(key);
    CHECK(pool.engineState(key) == litertlm::LiteRtLmEngineState::UNLOADED);
    CHECK(pool.loadedEngineKeys().empty());
  }

  TEST_CASE(
      "1.2 evictAllIdle while lease held — no pendingEviction, release → "
      "IDLE") {
    // evictAllIdle() skips LOADED engines and does NOT set pendingEviction.
    // Releasing the lease afterward must transition to IDLE, not UNLOADED.
    std::atomic<int> createCount{0};
    litertlm::LiteRtLmEnginePool pool({.maxLoadedModels = 3},
                                      makeCountingFactory(createCount));
    auto key = cpuKey("model_a");

    auto leaseResult = pool.acquireEngine(key, cpuConfig("model_a"));
    REQUIRE(leaseResult.ok());
    auto lease = std::move(*leaseResult);
    CHECK(pool.engineState(key) == litertlm::LiteRtLmEngineState::LOADED);

    pool.evictAllIdle();  // no IDLE engines — LOADED engine untouched
    CHECK(pool.engineState(key) == litertlm::LiteRtLmEngineState::LOADED);

    lease = {};  // release — pendingEviction was never set, so → IDLE
    CHECK(pool.engineState(key) == litertlm::LiteRtLmEngineState::IDLE);
  }

  TEST_CASE(
      "1.3 evictEngine while lease held — lease stays valid, engine "
      "accessible") {
    // Extends the existing deferred-eviction test to verify that the lease
    // handle remains valid and the engine pointer is non-null after
    // evictEngine().
    std::atomic<int> createCount{0};
    litertlm::LiteRtLmEnginePool pool({.maxLoadedModels = 3},
                                      makeCountingFactory(createCount));
    auto key = cpuKey("model_a");

    auto leaseResult = pool.acquireEngine(key, cpuConfig("model_a"));
    REQUIRE(leaseResult.ok());
    auto lease = std::move(*leaseResult);

    pool.evictEngine(key);

    CHECK(pool.engineState(key) == litertlm::LiteRtLmEngineState::LOADED);
    CHECK(lease.valid());
    CHECK(lease.engine() != nullptr);
    CHECK(pool.engineRefCount(key) == 1);

    lease = {};
    CHECK(pool.engineState(key) == litertlm::LiteRtLmEngineState::UNLOADED);
  }

  TEST_CASE("1.4 concurrent preload and acquire — single creator call") {
    // preloadEngine() holds mutex while setting state=LOADING, so by the time
    // it returns the entry is in the map. acquireEngine() then finds
    // state==LOADING and waits on the shared loadFuture rather than spawning a
    // second load.
    std::atomic<int> createCount{0};
    litertlm::LiteRtLmEnginePool pool(
        {.maxLoadedModels = 3},
        makeSlowCountingFactory(createCount, std::chrono::milliseconds(50)));
    auto key = cpuKey("model_a");

    pool.preloadEngine(key, cpuConfig("model_a"));
    CHECK(pool.engineState(key) == litertlm::LiteRtLmEngineState::LOADING);

    auto lease = pool.acquireEngine(key, cpuConfig("model_a"));
    REQUIRE(lease.ok());
    CHECK(createCount.load() == 1);
    CHECK(pool.engineState(key) == litertlm::LiteRtLmEngineState::LOADED);
  }

  TEST_CASE("1.5 preload on already-LOADED key — no second creator call") {
    // preloadEngine() is a no-op when state is LOADING, LOADED, or IDLE.
    // Verifies the guard for the LOADED case specifically.
    std::atomic<int> createCount{0};
    litertlm::LiteRtLmEnginePool pool({.maxLoadedModels = 3},
                                      makeCountingFactory(createCount));
    auto key = cpuKey("model_a");

    auto lease = pool.acquireEngine(key, cpuConfig("model_a"));
    REQUIRE(lease.ok());
    CHECK(createCount.load() == 1);
    CHECK(pool.engineState(key) == litertlm::LiteRtLmEngineState::LOADED);

    pool.preloadEngine(key, cpuConfig("model_a"));
    CHECK(createCount.load() == 1);
    CHECK(pool.engineState(key) == litertlm::LiteRtLmEngineState::LOADED);
  }

}  // TEST_SUITE
