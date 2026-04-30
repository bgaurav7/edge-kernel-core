#include <doctest/doctest.h>

#ifdef CK_WITH_LITERTLM

#include "LiteRtLmEnginePool.h"
#include "LiteRtLmEngineLease.h"

#include <chrono>
#include <optional>
#include <thread>

namespace {

namespace ck = cortexkernel::litertlm;
using Accel = com::cortexswarm::cortexkernel::ai::litertlm::LiteRtLmAccelerator;

static std::string primaryModelPath() {
  const char* p = std::getenv("LITERT_MODEL_PATH");
  return p ? std::string(p) : "";
}

static std::string secondaryModelPath() {
  const char* p = std::getenv("LITERT_MODEL_B_PATH");
  return p ? std::string(p) : "";
}

ck::LiteRtLmEngineKey cpuKey(const std::string& path) {
  return {path, Accel::CPU, false, false};
}

ck::EngineConfig cpuConfig(const std::string& path) {
  ck::EngineConfig cfg;
  cfg.modelPath = path;
  cfg.accelerator = Accel::CPU;
  return cfg;
}

}  // namespace

TEST_SUITE("LiteRtLmEnginePool [integration]") {

  TEST_CASE("load real model — engine is functional and state is LOADED") {
    if (primaryModelPath().empty()) {
      MESSAGE("LITERT_MODEL_PATH unset — skipping");
      return;
    }

    ck::LiteRtLmEnginePool pool({.maxLoadedModels = 2});
    auto key = cpuKey(primaryModelPath());

    auto lease = pool.acquireEngine(key, cpuConfig(primaryModelPath()));
    REQUIRE(lease.ok());
    REQUIRE(lease->engine() != nullptr);
    CHECK(pool.engineState(key) == ck::LiteRtLmEngineState::LOADED);
    CHECK(pool.engineRefCount(key) == 1);
  }

  TEST_CASE("release → IDLE, re-acquire → LOADED without reload") {
    if (primaryModelPath().empty()) {
      MESSAGE("LITERT_MODEL_PATH unset — skipping");
      return;
    }

    ck::LiteRtLmEnginePool pool({.maxLoadedModels = 2});
    auto key = cpuKey(primaryModelPath());

    ::litert::lm::Engine* enginePtr = nullptr;
    {
      auto lease = pool.acquireEngine(key, cpuConfig(primaryModelPath()));
      REQUIRE(lease.ok());
      enginePtr = lease->engine();
    }
    CHECK(pool.engineState(key) == ck::LiteRtLmEngineState::IDLE);

    auto lease2 = pool.acquireEngine(key, cpuConfig(primaryModelPath()));
    REQUIRE(lease2.ok());
    // Same engine instance reused — no reload.
    CHECK(lease2->engine() == enginePtr);
    CHECK(pool.engineState(key) == ck::LiteRtLmEngineState::LOADED);
  }

  TEST_CASE("two models concurrent load and eviction") {
    if (primaryModelPath().empty() || secondaryModelPath().empty()) {
      MESSAGE("LITERT_MODEL_PATH or LITERT_MODEL_B_PATH unset — skipping");
      return;
    }

    ck::LiteRtLmEnginePool pool({.maxLoadedModels = 2, .idleEvictionSeconds = 1});
    auto keyA = cpuKey(primaryModelPath());
    auto keyB = cpuKey(secondaryModelPath());

    std::optional<ck::LiteRtLmEngineLease> leaseA, leaseB;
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
    CHECK(pool.engineState(keyA) == ck::LiteRtLmEngineState::LOADED);
    CHECK(pool.engineState(keyB) == ck::LiteRtLmEngineState::LOADED);

    // Release A — should go IDLE.
    leaseA.reset();
    CHECK(pool.engineState(keyA) == ck::LiteRtLmEngineState::IDLE);
    CHECK(pool.engineState(keyB) == ck::LiteRtLmEngineState::LOADED);

    // Explicit idle eviction.
    pool.evictAllIdle();
    CHECK(pool.engineState(keyA) == ck::LiteRtLmEngineState::UNLOADED);
    CHECK(pool.engineState(keyB) == ck::LiteRtLmEngineState::LOADED);

    // Release B.
    leaseB.reset();
    CHECK(pool.engineState(keyB) == ck::LiteRtLmEngineState::IDLE);
  }

  TEST_CASE("corrupt model path — error returned, pool clean") {
    ck::LiteRtLmEnginePool pool({.maxLoadedModels = 2});
    ck::LiteRtLmEngineKey key{"/no/such/file.litertlm", Accel::CPU, false, false};
    ck::EngineConfig cfg;
    cfg.modelPath = "/no/such/file.litertlm";
    cfg.accelerator = Accel::CPU;

    auto lease = pool.acquireEngine(key, cfg);
    CHECK(!lease.ok());
    CHECK(pool.engineState(key) == ck::LiteRtLmEngineState::UNLOADED);
    CHECK(pool.loadedEngineKeys().empty());
  }

}  // TEST_SUITE

#endif  // CK_WITH_LITERTLM
