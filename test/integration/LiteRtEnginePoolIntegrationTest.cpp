#include <doctest/doctest.h>

#ifdef CK_WITH_LITERTLM

#include "LiteRtEnginePool.h"
#include "LiteRtEngineLease.h"

#include <chrono>
#include <optional>
#include <thread>

namespace {

namespace ck = cortexkernel::litertlm;
using Accel = com::cortexswarm::cortexkernel::ai::litertlm::LiteRtAccelerator;

static std::string primaryModelPath() {
  const char* p = std::getenv("LITERT_MODEL_PATH");
  return p ? std::string(p) : "";
}

static std::string secondaryModelPath() {
  const char* p = std::getenv("LITERT_MODEL_B_PATH");
  return p ? std::string(p) : "";
}

ck::LiteRtEngineKey cpuKey(const std::string& path) {
  return {path, Accel::CPU, false, false};
}

ck::EngineConfig cpuConfig(const std::string& path) {
  ck::EngineConfig cfg;
  cfg.modelPath = path;
  cfg.accelerator = Accel::CPU;
  return cfg;
}

}  // namespace

TEST_SUITE("LiteRtEnginePool [integration]") {

  TEST_CASE("load real model — engine is functional and state is LOADED") {
    if (primaryModelPath().empty()) {
      MESSAGE("LITERT_MODEL_PATH unset — skipping");
      return;
    }

    ck::LiteRtEnginePool pool({.maxLoadedModels = 2});
    auto key = cpuKey(primaryModelPath());

    auto lease = pool.acquireEngine(key, cpuConfig(primaryModelPath()));
    REQUIRE(lease.ok());
    REQUIRE(lease->engine() != nullptr);
    CHECK(pool.engineState(key) == ck::LiteRtEngineState::LOADED);
    CHECK(pool.engineRefCount(key) == 1);
  }

  TEST_CASE("release → IDLE, re-acquire → LOADED without reload") {
    if (primaryModelPath().empty()) {
      MESSAGE("LITERT_MODEL_PATH unset — skipping");
      return;
    }

    ck::LiteRtEnginePool pool({.maxLoadedModels = 2});
    auto key = cpuKey(primaryModelPath());

    ::litert::lm::Engine* enginePtr = nullptr;
    {
      auto lease = pool.acquireEngine(key, cpuConfig(primaryModelPath()));
      REQUIRE(lease.ok());
      enginePtr = lease->engine();
    }
    CHECK(pool.engineState(key) == ck::LiteRtEngineState::IDLE);

    auto lease2 = pool.acquireEngine(key, cpuConfig(primaryModelPath()));
    REQUIRE(lease2.ok());
    // Same engine instance reused — no reload.
    CHECK(lease2->engine() == enginePtr);
    CHECK(pool.engineState(key) == ck::LiteRtEngineState::LOADED);
  }

  TEST_CASE("two models concurrent load and eviction") {
    if (primaryModelPath().empty() || secondaryModelPath().empty()) {
      MESSAGE("LITERT_MODEL_PATH or LITERT_MODEL_B_PATH unset — skipping");
      return;
    }

    ck::LiteRtEnginePool pool({.maxLoadedModels = 2, .idleEvictionSeconds = 1});
    auto keyA = cpuKey(primaryModelPath());
    auto keyB = cpuKey(secondaryModelPath());

    std::optional<ck::LiteRtEngineLease> leaseA, leaseB;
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
    CHECK(pool.engineState(keyA) == ck::LiteRtEngineState::LOADED);
    CHECK(pool.engineState(keyB) == ck::LiteRtEngineState::LOADED);

    // Release A — should go IDLE.
    leaseA.reset();
    CHECK(pool.engineState(keyA) == ck::LiteRtEngineState::IDLE);
    CHECK(pool.engineState(keyB) == ck::LiteRtEngineState::LOADED);

    // Explicit idle eviction.
    pool.evictAllIdle();
    CHECK(pool.engineState(keyA) == ck::LiteRtEngineState::UNLOADED);
    CHECK(pool.engineState(keyB) == ck::LiteRtEngineState::LOADED);

    // Release B.
    leaseB.reset();
    CHECK(pool.engineState(keyB) == ck::LiteRtEngineState::IDLE);
  }

  TEST_CASE("corrupt model path — error returned, pool clean") {
    ck::LiteRtEnginePool pool({.maxLoadedModels = 2});
    ck::LiteRtEngineKey key{"/no/such/file.litertlm", Accel::CPU, false, false};
    ck::EngineConfig cfg;
    cfg.modelPath = "/no/such/file.litertlm";
    cfg.accelerator = Accel::CPU;

    auto lease = pool.acquireEngine(key, cfg);
    CHECK(!lease.ok());
    CHECK(pool.engineState(key) == ck::LiteRtEngineState::UNLOADED);
    CHECK(pool.loadedEngineKeys().empty());
  }

}  // TEST_SUITE

#endif  // CK_WITH_LITERTLM
