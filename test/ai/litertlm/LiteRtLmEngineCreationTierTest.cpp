#include <doctest/doctest.h>

#include <memory>

#include "LiteRtLmEngine.h"
#include "LiteRtLmEnginePool.h"
#include "absl/status/status.h"
#include "absl/status/statusor.h"
#include "runtime/components/tokenizer.h"
#include "runtime/engine/engine.h"
#include "runtime/engine/engine_settings.h"

namespace {

namespace ai = ::cortexkernel::core::ai;
namespace litertlm = ::cortexkernel::litertlm;
using Accel = ai::AiAccelerator;
using Tier = litertlm::EngineCreationTier;

// Minimal Engine stub — pool state-machine and tier tests never call inference.
class MinimalFakeEngine final : public ::litert::lm::Engine {
 public:
  absl::StatusOr<std::unique_ptr<Session>> CreateSession(
      const ::litert::lm::SessionConfig&) override {
    return absl::UnimplementedError("MinimalFakeEngine");
  }
  const ::litert::lm::EngineSettings& GetEngineSettings() const override {
    std::terminate();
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

// EngineCreatorEx that always succeeds and records the tier + availability
// it was told to use (via EngineCreationResult).
litertlm::LiteRtLmEnginePool::EngineCreator makeSuccessCreator() {
  return [](const litertlm::EngineConfig&)
             -> absl::StatusOr<std::unique_ptr<::litert::lm::Engine>> {
    return std::make_unique<MinimalFakeEngine>();
  };
}

litertlm::LiteRtLmEnginePool::EngineCreator makeFailCreator() {
  return [](const litertlm::EngineConfig&)
             -> absl::StatusOr<std::unique_ptr<::litert::lm::Engine>> {
    return absl::InternalError("injected failure");
  };
}

litertlm::EngineConfig textOnlyConfig() {
  litertlm::EngineConfig cfg;
  cfg.modelPath = "/fake/model.::cortexkernel::litertlm";
  cfg.accelerator = Accel::CPU;
  cfg.enableVision = false;
  cfg.enableAudio = false;
  return cfg;
}

litertlm::EngineConfig visionConfig() {
  auto cfg = textOnlyConfig();
  cfg.enableVision = true;
  cfg.visionAccelerator = Accel::GPU;
  return cfg;
}

litertlm::LiteRtLmEngineKey keyFor(const litertlm::EngineConfig& cfg) {
  return litertlm::LiteRtLmEngineKey::fromConfig(cfg);
}

}  // namespace

// ─── Tier tracking via pool query methods
// ─────────────────────────────────────

TEST_SUITE("EngineCreationTier — pool query methods") {
  TEST_CASE(
      "text-only success creator → REQUESTED tier, vision=false, audio=false") {
    litertlm::LiteRtLmEnginePool pool({.maxLoadedModels = 1},
                                      makeSuccessCreator());
    auto cfg = textOnlyConfig();
    auto key = keyFor(cfg);

    auto lease = pool.acquireEngine(key, cfg);
    REQUIRE(lease.ok());

    CHECK(pool.creationTier(key) == Tier::REQUESTED);
    CHECK(pool.visionAvailable(key, false) == false);
    CHECK(pool.audioAvailable(key, false) == false);
  }

  TEST_CASE("vision config + success creator → REQUESTED tier, vision=true") {
    litertlm::LiteRtLmEnginePool pool({.maxLoadedModels = 1},
                                      makeSuccessCreator());
    auto cfg = visionConfig();
    auto key = keyFor(cfg);

    auto lease = pool.acquireEngine(key, cfg);
    REQUIRE(lease.ok());

    CHECK(pool.creationTier(key) == Tier::REQUESTED);
    CHECK(pool.visionAvailable(key, false) == true);
    CHECK(pool.audioAvailable(key, false) == false);
  }

  TEST_CASE("failed load → entry removed, queries return defaults") {
    litertlm::LiteRtLmEnginePool pool({.maxLoadedModels = 1},
                                      makeFailCreator());
    auto cfg = visionConfig();
    auto key = keyFor(cfg);

    auto lease = pool.acquireEngine(key, cfg);
    REQUIRE_FALSE(lease.ok());

    // Entry removed after failed load — query returns defaults.
    CHECK(pool.creationTier(key) == Tier::REQUESTED);
    CHECK(pool.visionAvailable(key, true) == true);    // uses configDefault
    CHECK(pool.visionAvailable(key, false) == false);  // uses configDefault
  }

  TEST_CASE(
      "unloaded key → creationTier returns REQUESTED, availability uses "
      "configDefault") {
    litertlm::LiteRtLmEnginePool pool({.maxLoadedModels = 1},
                                      makeSuccessCreator());
    auto cfg = visionConfig();
    auto key = keyFor(cfg);
    // Never loaded — queries should return safe defaults.
    CHECK(pool.creationTier(key) == Tier::REQUESTED);
    CHECK(pool.visionAvailable(key, true) == true);
    CHECK(pool.visionAvailable(key, false) == false);
  }
}

// ─── LiteRtLmEngine accessor delegation ──────────────────────────────────────

TEST_SUITE("LiteRtLmEngine — creationTier / visionAvailable / audioAvailable") {
  TEST_CASE("text-only engine — accessors before and after load") {
    auto cfg = textOnlyConfig();
    auto pool = std::make_shared<litertlm::LiteRtLmEnginePool>(
        litertlm::LiteRtLmEnginePoolConfig{.maxLoadedModels = 1},
        makeSuccessCreator());
    litertlm::LiteRtLmEngine engine(cfg, pool);

    // Before load: config-based defaults.
    CHECK(engine.visionAvailable() == false);
    CHECK(engine.audioAvailable() == false);
    CHECK(engine.creationTier() == Tier::REQUESTED);

    auto lease = engine.acquireLease();
    REQUIRE(lease.ok());

    // After load: actual values from EngineCreationResult.
    CHECK(engine.creationTier() == Tier::REQUESTED);
    CHECK(engine.visionAvailable() == false);
    CHECK(engine.audioAvailable() == false);
  }

  TEST_CASE("vision engine — visionAvailable=true after load") {
    auto cfg = visionConfig();
    auto pool = std::make_shared<litertlm::LiteRtLmEnginePool>(
        litertlm::LiteRtLmEnginePoolConfig{.maxLoadedModels = 1},
        makeSuccessCreator());
    litertlm::LiteRtLmEngine engine(cfg, pool);

    // Before load: config intent.
    CHECK(engine.visionAvailable() == true);

    auto lease = engine.acquireLease();
    REQUIRE(lease.ok());

    CHECK(engine.creationTier() == Tier::REQUESTED);
    CHECK(engine.visionAvailable() == true);
  }
}

// ─── Audio accelerator defaults ──────────────────────────────────────────────

TEST_SUITE("Audio accelerator — EngineConfig defaults") {
  TEST_CASE("EngineConfig default audioAccelerator is CPU") {
    litertlm::EngineConfig cfg;
    CHECK(cfg.audioAccelerator == Accel::CPU);
  }

  TEST_CASE("EngineConfig default visionAccelerator is GPU — unchanged") {
    litertlm::EngineConfig cfg;
    CHECK(cfg.visionAccelerator == Accel::GPU);
  }

  TEST_CASE(
      "audio-only config with CPU accelerator — success creator records "
      "REQUESTED + audio=true") {
    litertlm::LiteRtLmEnginePool pool({.maxLoadedModels = 1},
                                      makeSuccessCreator());
    litertlm::EngineConfig cfg;
    cfg.modelPath = "/fake/model.::cortexkernel::litertlm";
    cfg.enableAudio = true;
    cfg.enableVision = false;
    cfg.audioAccelerator = Accel::CPU;
    auto key = litertlm::LiteRtLmEngineKey::fromConfig(cfg);

    auto lease = pool.acquireEngine(key, cfg);
    REQUIRE(lease.ok());

    CHECK(pool.creationTier(key) == Tier::REQUESTED);
    CHECK(pool.audioAvailable(key, false) == true);
    CHECK(pool.visionAvailable(key, false) == false);
  }
}

// ─── Backward-compatible EngineCreator wrapping
// ───────────────────────────────

TEST_SUITE("EnginePool — backward-compatible EngineCreator wrapping") {
  TEST_CASE("old-style EngineCreator still works — REQUESTED tier recorded") {
    // Existing test-style creator (returns unique_ptr<Engine>).
    litertlm::LiteRtLmEnginePool::EngineCreator legacy =
        [](const litertlm::EngineConfig&)
        -> absl::StatusOr<std::unique_ptr<::litert::lm::Engine>> {
      return std::make_unique<MinimalFakeEngine>();
    };

    litertlm::LiteRtLmEnginePool pool({.maxLoadedModels = 1},
                                      std::move(legacy));
    auto cfg = visionConfig();
    auto key = keyFor(cfg);

    auto lease = pool.acquireEngine(key, cfg);
    REQUIRE(lease.ok());

    // Wrapped creators record REQUESTED tier and config availability.
    CHECK(pool.creationTier(key) == Tier::REQUESTED);
    CHECK(pool.visionAvailable(key, false) ==
          true);  // enableVision=true in config
    CHECK(pool.audioAvailable(key, false) ==
          false);  // enableAudio=false in config
  }
}
