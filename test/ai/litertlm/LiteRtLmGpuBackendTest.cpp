#include <doctest/doctest.h>

#include "LiteRtLmChatCompletion.h"
#include "LiteRtLmEmbedding.h"
#include "LiteRtLmTextGeneration.h"

#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtLmSettings.h>

#include <cstdlib>
#include <string>

namespace lime_ai = com::cortexswarm::cortexkernel::ai::litertlm;
namespace lime_core = com::cortexswarm::cortexkernel::core;

#ifdef CK_WITH_LITERTLM
TEST_CASE("LiteRtLmEngine GPU backend — init and single inference") {
  const char* modelPath = std::getenv("LITERT_MODEL_PATH");
  if (modelPath == nullptr) {
    MESSAGE("LITERT_MODEL_PATH unset — skipping GPU backend tests");
    return;
  }

  cortexkernel::litertlm::EngineConfig cfg;
  cfg.modelPath = modelPath;
  cfg.accelerator = lime_ai::LiteRtLmAccelerator::GPU;
  cfg.allowFallback = false;

  cortexkernel::litertlm::LiteRtLmEngine engine(cfg);
  auto lease = engine.acquireLease();
  if (!lease.ok()) {
    MESSAGE("GPU engine init failed (no GPU hardware?): " << lease.status().message());
    return;
  }
  CHECK(lease->valid());

  // GPU engine available — run one short inference via the public Lime surface.
  lime_ai::LiteRtLmSettings settings;
  settings.model_path = modelPath;
  settings.accelerator = lime_ai::LiteRtLmAccelerator::GPU;
  settings.allow_fallback = false;

  auto cc = lime_ai::LiteRtLmChatCompletion::make("gpu-smoke", settings);

  lime_core::ChatMessage userMsg;
  userMsg.role = lime_core::ChatRole::USER;
  lime_core::ContentPart part;
  part.type = lime_core::ContentPartType::TEXT;
  part.text = "Say one word.";
  userMsg.parts = {part};

  lime_core::ExecutionSettings execSettings;
  const auto result = cc->run_completion({userMsg}, execSettings);
  INFO("GPU backend output: '", result.text, "'");
  CHECK(!result.text.empty());
}
#endif  // CK_WITH_LITERTLM
