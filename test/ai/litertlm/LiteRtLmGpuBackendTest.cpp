#include <doctest/doctest.h>

#include <litekernel/core/ai/AiSettings.h>
#include <litekernel/core/ai/ChatCompletionConnector.h>
#include <litekernel/core/ai/EmbeddingGenerationConnector.h>
#include <litekernel/core/ai/TextGenerationConnector.h>
#include <litekernel/core/ai/litertlm/LiteRtLm.h>

#include <cstdlib>
#include <string>

#include "LiteRtLmChatCompletion.h"
#include "LiteRtLmEmbedding.h"
#include "LiteRtLmTextGeneration.h"

namespace ai = ::litekernel::core::ai;
namespace litertlm = ::litekernel::litertlm;

#ifdef LITEKERNEL_WITH_LITERTLM
TEST_CASE("LiteRtLmEngine GPU backend — init and single inference") {
  const char* modelPath = std::getenv("LITERT_MODEL_PATH");
  if (modelPath == nullptr) {
    MESSAGE("LITERT_MODEL_PATH unset — skipping GPU backend tests");
    return;
  }

  litertlm::EngineConfig cfg;
  cfg.modelPath = modelPath;
  cfg.accelerator = ai::AiAccelerator::GPU;
  cfg.allowFallback = false;

  litertlm::LiteRtLmEngine engine(cfg);
  auto lease = engine.acquireLease();
  if (!lease.ok()) {
    MESSAGE("GPU engine init failed (no GPU hardware?): "
            << lease.status().message());
    return;
  }
  CHECK(lease->valid());

  // GPU engine available — run one short inference via the public Lime surface.
  ai::AiSettings settings;
  settings.model_path = modelPath;
  settings.accelerator = ai::AiAccelerator::GPU;
  settings.allow_fallback = false;

  auto cc = ai::litertlm::LiteRtLm::make_chat_completion("gpu-smoke", settings);

  ai::ChatMessage userMsg;
  userMsg.role = ai::ChatRole::USER;
  ai::ContentPart part;
  part.type = ai::ContentPartType::TEXT;
  part.text = "Say one word.";
  userMsg.parts = {part};

  ai::ExecutionSettings execSettings;
  const auto result = cc->run_completion({userMsg}, execSettings);
  INFO("GPU backend output: '", result.text, "'");
  CHECK(!result.text.empty());
}
#endif  // LITEKERNEL_WITH_LITERTLM
