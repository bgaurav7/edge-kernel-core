#include <doctest/doctest.h>

#include <edgekernel/core/ai/AiSettings.h>
#include <edgekernel/core/ai/ChatCompletionConnector.h>
#include <edgekernel/core/ai/EmbeddingGenerationConnector.h>
#include <edgekernel/core/ai/TextGenerationConnector.h>
#include <edgekernel/core/ai/litertlm/LiteRtLm.h>

#include <cstdlib>
#include <string>

#include "LiteRtLmChatCompletion.h"
#include "LiteRtLmEmbedding.h"
#include "LiteRtLmTextGeneration.h"
#include "testutil/LiteRtLmTestEngine.h"

namespace ai = ::edgekernel::core::ai;
namespace litertlm = ::edgekernel::litertlm;

#ifdef EDGEKERNEL_WITH_LITERTLM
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

  auto engine = litertlm::testutil::loadTestEngine(cfg);
  if (!engine) {
    MESSAGE("GPU engine init failed (no GPU hardware?)");
    return;
  }

  // GPU engine available — run one short inference via the public Lime surface.
  ai::AiSettings settings;
  settings.model_path = modelPath;
  settings.accelerator = ai::AiAccelerator::GPU;
  settings.allow_fallback = false;

  auto cc = ai::litertlm::LiteRtLm::make_chat_completion(modelPath, settings);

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
#endif  // EDGEKERNEL_WITH_LITERTLM
