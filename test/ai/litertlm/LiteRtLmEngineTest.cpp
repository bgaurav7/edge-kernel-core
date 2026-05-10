#include <doctest/doctest.h>

#include "LiteRtLmEngine.h"
#include "LiteRtLmEnginePool.h"

#include "runtime/engine/engine.h"
#include "runtime/engine/engine_settings.h"
#include "runtime/components/tokenizer.h"

#include "absl/status/status.h"
#include "absl/status/statusor.h"

#include <atomic>
#include <memory>

namespace {

namespace ck = cortexkernel::litertlm;
using Accel = com::cortexswarm::cortexkernel::ai::litertlm::LiteRtLmAccelerator;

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
  absl::StatusOr<::litert::lm::AudioExecutorProperties> GetAudioExecutorProperties()
      const override {
    return absl::UnimplementedError("fake");
  }
  absl::StatusOr<::litert::lm::VisionExecutorProperties> GetVisionExecutorProperties()
      const override {
    return absl::UnimplementedError("fake");
  }
};

struct CountingCreator {
  std::atomic<int> callCount{0};

  ck::LiteRtLmEnginePool::EngineCreator make() {
    return [this](const ck::EngineConfig&)
               -> absl::StatusOr<std::unique_ptr<::litert::lm::Engine>> {
      ++callCount;
      return std::make_unique<MinimalFakeEngine>();
    };
  }
};

ck::LiteRtLmEnginePool::EngineCreator makeFakeCreator() {
  return [](const ck::EngineConfig&)
             -> absl::StatusOr<std::unique_ptr<::litert::lm::Engine>> {
    return std::make_unique<MinimalFakeEngine>();
  };
}

ck::EngineConfig minimalConfig() {
  ck::EngineConfig cfg;
  cfg.modelPath = "/fake/model.tflite";
  return cfg;
}

}  // namespace

TEST_CASE("Default constructor creates private pool") {
  ck::LiteRtLmEngine engine(minimalConfig());
  ck::LiteRtLmEnginePool& p = engine.pool();
  CHECK(p.loadedEngineKeys().empty());
}

TEST_CASE("Injected shared pool is used for lease acquisition") {
  CountingCreator cc;
  auto pool = std::make_shared<ck::LiteRtLmEnginePool>(
      ck::LiteRtLmEnginePoolConfig{}, cc.make());

  ck::LiteRtLmEngine engine(minimalConfig(), pool);

  auto leaseResult = engine.acquireLease();
  REQUIRE(leaseResult.ok());
  CHECK(cc.callCount == 1);
}

TEST_CASE("Different accelerator configs produce distinct engine keys") {
  ck::EngineConfig config_cpu = minimalConfig();
  config_cpu.accelerator = Accel::CPU;

  ck::EngineConfig config_gpu = minimalConfig();
  config_gpu.accelerator = Accel::GPU;

  ck::EngineConfig config_auto = minimalConfig();
  config_auto.accelerator = Accel::AUTO;

  auto key_cpu  = ck::LiteRtLmEngineKey::fromConfig(config_cpu);
  auto key_gpu  = ck::LiteRtLmEngineKey::fromConfig(config_gpu);
  auto key_auto = ck::LiteRtLmEngineKey::fromConfig(config_auto);

  // CPU is always distinct from GPU/AUTO.
  CHECK(!(key_cpu == key_gpu));
  CHECK(!(key_cpu == key_auto));

  // AUTO is normalized to the platform-effective best backend so that an AUTO
  // request and an equivalent explicit request share the same pool entry rather
  // than loading the same model twice.
  //   Android : AUTO → NPU  (differs from GPU key)
  //   iOS     : AUTO → CPU  (same as CPU key; differs from GPU key)
  //   macOS / Windows / Linux : AUTO → GPU  (same as GPU key)
#if defined(__ANDROID__)
  CHECK(!(key_gpu == key_auto));   // AUTO=NPU ≠ GPU
#else
  CHECK(key_gpu == key_auto);      // AUTO=GPU on iOS/macOS/Windows/Linux
#endif
}

TEST_CASE("Identical configs produce equal engine keys") {
  ck::EngineConfig cfg_a = minimalConfig();
  cfg_a.accelerator = Accel::CPU;
  ck::EngineConfig cfg_b = cfg_a;

  auto key_a = ck::LiteRtLmEngineKey::fromConfig(cfg_a);
  auto key_b = ck::LiteRtLmEngineKey::fromConfig(cfg_b);

  CHECK(key_a == key_b);
}

TEST_CASE("preload() calls pool preloadEngine exactly once per key") {
  CountingCreator cc;
  auto pool = std::make_shared<ck::LiteRtLmEnginePool>(
      ck::LiteRtLmEnginePoolConfig{}, cc.make());
  ck::LiteRtLmEngine engine(minimalConfig(), pool);

  engine.preload();
  // acquireLease() blocks until the async load completes and holds LOADED state
  auto lease = engine.acquireLease();
  REQUIRE(lease.ok());
  CHECK(cc.callCount == 1);

  // Second preload on LOADED engine — pool no-op: creator not called again
  engine.preload();
  CHECK(cc.callCount == 1);
}

TEST_CASE("acquireLease on exhausted pool returns ResourceExhausted") {
  ck::LiteRtLmEnginePoolConfig poolConfig;
  poolConfig.maxLoadedModels = 1;
  auto pool = std::make_shared<ck::LiteRtLmEnginePool>(poolConfig, makeFakeCreator());

  ck::EngineConfig cfg_a = minimalConfig();
  cfg_a.modelPath = "/fake/model_a.tflite";
  ck::LiteRtLmEngine engine_a(cfg_a, pool);

  ck::EngineConfig cfg_b = minimalConfig();
  cfg_b.modelPath = "/fake/model_b.tflite";
  ck::LiteRtLmEngine engine_b(cfg_b, pool);

  // Acquire and hold the single available pool slot
  auto lease1 = engine_a.acquireLease();
  REQUIRE(lease1.ok());
  REQUIRE(lease1->valid());

  // Different key, pool at capacity with no IDLE to evict — must fail
  auto lease2 = engine_b.acquireLease();
  REQUIRE(!lease2.ok());
  CHECK(lease2.status().code() == absl::StatusCode::kResourceExhausted);

  // First lease unaffected
  CHECK(lease1->valid());
}
