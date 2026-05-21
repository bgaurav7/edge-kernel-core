#include <doctest/doctest.h>

#include <chrono>
#include <optional>
#include <thread>

#include "LiteRtLmEngineLease.h"
#include "LiteRtLmEnginePool.h"
#include "testutil/ModelGuard.h"

namespace {

namespace ai = ::cortexkernel::core::ai;
namespace litertlm = ::cortexkernel::litertlm;
using Accel = ai::AiAccelerator;

static std::string primaryModelPath() {
  const char* p = std::getenv("LITERT_MODEL_PATH");
  return p ? std::string(p) : "";
}

static std::string secondaryModelPath() {
  const char* p = std::getenv("LITERT_MODEL_B_PATH");
  return p ? std::string(p) : "";
}

litertlm::LiteRtLmEngineKey cpuKey(const std::string& path) {
  return {path, Accel::CPU, false, false};
}

litertlm::EngineConfig cpuConfig(const std::string& path) {
  litertlm::EngineConfig cfg;
  cfg.modelPath = path;
  cfg.accelerator = Accel::CPU;
  return cfg;
}

}  // namespace

TEST_SUITE("LiteRtLmEnginePool [integration]") {
  TEST_CASE("load real model — engine is functional and state is LOADED") {
    SKIP_IF_NO_MODEL();

    litertlm::LiteRtLmEnginePool pool({.maxLoadedModels = 2});
    auto key = cpuKey(primaryModelPath());

    auto lease = pool.acquireEngine(key, cpuConfig(primaryModelPath()));
    REQUIRE(lease.ok());
    REQUIRE(lease->engine() != nullptr);
    CHECK(pool.engineState(key) == litertlm::LiteRtLmEngineState::LOADED);
    CHECK(pool.engineRefCount(key) == 1);
  }

  TEST_CASE("release → IDLE, re-acquire → LOADED without reload") {
    SKIP_IF_NO_MODEL();

    litertlm::LiteRtLmEnginePool pool({.maxLoadedModels = 2});
    auto key = cpuKey(primaryModelPath());

    ::litert::lm::Engine* enginePtr = nullptr;
    {
      auto lease = pool.acquireEngine(key, cpuConfig(primaryModelPath()));
      REQUIRE(lease.ok());
      enginePtr = lease->engine();
    }
    CHECK(pool.engineState(key) == litertlm::LiteRtLmEngineState::IDLE);

    auto lease2 = pool.acquireEngine(key, cpuConfig(primaryModelPath()));
    REQUIRE(lease2.ok());
    // Same engine instance reused — no reload.
    CHECK(lease2->engine() == enginePtr);
    CHECK(pool.engineState(key) == litertlm::LiteRtLmEngineState::LOADED);
  }

  TEST_CASE("two models concurrent load and eviction") {
    SKIP_IF_NO_MODEL();
    SKIP_IF_NO_MODEL_B();

    litertlm::LiteRtLmEnginePool pool(
        {.maxLoadedModels = 2, .idleEvictionSeconds = 1});
    auto keyA = cpuKey(primaryModelPath());
    auto keyB = cpuKey(secondaryModelPath());

    std::optional<litertlm::LiteRtLmEngineLease> leaseA, leaseB;
    std::thread tA([&]() {
      auto r = pool.acquireEngine(keyA, cpuConfig(primaryModelPath()));
      if (r.ok()) leaseA = std::move(*r);
    });
    std::thread tB([&]() {
      auto r = pool.acquireEngine(keyB, cpuConfig(secondaryModelPath()));
      if (r.ok()) leaseB = std::move(*r);
    });
    tA.join();
    tB.join();

    REQUIRE(leaseA.has_value());
    REQUIRE(leaseB.has_value());
    CHECK(pool.engineState(keyA) == litertlm::LiteRtLmEngineState::LOADED);
    CHECK(pool.engineState(keyB) == litertlm::LiteRtLmEngineState::LOADED);

    // Release A — should go IDLE.
    leaseA.reset();
    CHECK(pool.engineState(keyA) == litertlm::LiteRtLmEngineState::IDLE);
    CHECK(pool.engineState(keyB) == litertlm::LiteRtLmEngineState::LOADED);

    // Explicit idle eviction.
    pool.evictAllIdle();
    CHECK(pool.engineState(keyA) == litertlm::LiteRtLmEngineState::UNLOADED);
    CHECK(pool.engineState(keyB) == litertlm::LiteRtLmEngineState::LOADED);

    // Release B.
    leaseB.reset();
    CHECK(pool.engineState(keyB) == litertlm::LiteRtLmEngineState::IDLE);
  }

  TEST_CASE("corrupt model path — error returned, pool clean") {
    litertlm::LiteRtLmEnginePool pool({.maxLoadedModels = 2});
    litertlm::LiteRtLmEngineKey key{"/no/such/file.task", Accel::CPU, false,
                                    false};
    litertlm::EngineConfig cfg;
    cfg.modelPath = "/no/such/file.task";
    cfg.accelerator = Accel::CPU;

    auto lease = pool.acquireEngine(key, cfg);
    CHECK(!lease.ok());
    CHECK(pool.engineState(key) == litertlm::LiteRtLmEngineState::UNLOADED);
    CHECK(pool.loadedEngineKeys().empty());
  }

}  // TEST_SUITE
