// LiteRtLm engine lifecycle tests.
// Uses internal cortexkernel::litertlm API — cannot be expressed via public Gluecodium API.
// All factory, model-id, attributes, embedding, and single-turn tests have been
// migrated to test/core/ai/ConnectorFactoryTest.cpp.

#include <doctest/doctest.h>
#include "testutil/ModelGuard.h"

#include "LiteRtLmChatCompletion.h"
#include "LiteRtLmEngine.h"

#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtLmAccelerator.h>
#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtLmSettings.h>

#include <memory>
#include <string>

namespace lime_ai = com::cortexswarm::cortexkernel::ai::litertlm;

// ─────────────────────────────────────────────────────────────────────────────
// Runtime tests — require $LITERT_MODEL_PATH and a full CK_WITH_LITERTLM build.
// ─────────────────────────────────────────────────────────────────────────────

TEST_CASE("LiteRtLmEngine lifecycle") {
  SKIP_IF_NO_MODEL();
  const char* modelPath = getLiteRtModelPath();

  cortexkernel::litertlm::EngineConfig cfg;
  cfg.modelPath = modelPath;
  cfg.accelerator = lime_ai::LiteRtLmAccelerator::CPU;
  cfg.allowFallback = true;

  SUBCASE("init and teardown do not crash") {
    cortexkernel::litertlm::LiteRtLmEngine engine(cfg);
    auto lease = engine.acquireLease();
    REQUIRE(lease.ok());
    CHECK(lease->valid());
  }

  SUBCASE("CPU backend is not GPU") {
    cortexkernel::litertlm::LiteRtLmEngine engine(cfg);
    CHECK(engine.config().accelerator == lime_ai::LiteRtLmAccelerator::CPU);
  }

  SUBCASE("shared_ptr double-release is safe") {
    auto e1 = std::make_shared<cortexkernel::litertlm::LiteRtLmEngine>(cfg);
    auto e2 = e1;
    e1.reset();
    CHECK(e2.use_count() == 1);
    e2.reset();
  }
}
