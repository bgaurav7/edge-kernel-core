#include <doctest/doctest.h>

#include "LiteRtChatCompletion.h"
#include "LiteRtEmbedding.h"
#include "LiteRtTextGeneration.h"

#include <cmath>
#include <cstdlib>

TEST_CASE("LiteRt integration tests are env gated") {
  const char* modelPath = std::getenv("LITERT_MODEL_PATH");
  if (modelPath == nullptr) {
    CHECK(true);
    return;
  }

  SUBCASE("LiteRtChatCompletion_smoke") {
    cortexkernel::litertlm::LiteRtChatCompletion::Config cfg;
    cfg.modelId = "gemma-4-E2B-it";
    cfg.engineConfig.modelPath = modelPath;
    auto connector = std::make_shared<cortexkernel::litertlm::LiteRtChatCompletion>(cfg);

    com::cortexswarm::cortexkernel::core::ChatMessage userMsg;
    userMsg.role = com::cortexswarm::cortexkernel::core::ChatRole::USER;
    com::cortexswarm::cortexkernel::core::ContentPart part;
    part.type = com::cortexswarm::cortexkernel::core::ContentPartType::TEXT;
    part.text = "Hello";
    userMsg.parts = {part};
    com::cortexswarm::cortexkernel::core::ExecutionSettings settings;
    const auto result = connector->run_completion({userMsg}, settings);
    CHECK_FALSE(result.text.empty());
  }

  SUBCASE("LiteRtTextGeneration_smoke") {
    cortexkernel::litertlm::LiteRtTextGeneration::Config cfg;
    cfg.modelId = "gemma-4-E2B-it";
    cfg.engineConfig.modelPath = modelPath;
    auto connector = std::make_shared<cortexkernel::litertlm::LiteRtTextGeneration>(cfg);
    com::cortexswarm::cortexkernel::core::ExecutionSettings settings;
    const auto result = connector->run_generation("Hello", settings);
    CHECK_FALSE(result.text.empty());
  }

  SUBCASE("LiteRtEmbedding_dimension_and_norm") {
    cortexkernel::litertlm::LiteRtEmbedding::Config cfg;
    cfg.modelId = "gemma-4-E2B-it";
    cfg.sessionConfig.modelPath = modelPath;
    cfg.sessionConfig.embeddingDimension = 256;
    cfg.normalizeOutput = true;
    auto connector = std::make_shared<cortexkernel::litertlm::LiteRtEmbedding>(cfg);
    const auto out = connector->generate_embedding("Hello");
    CHECK(out.size() == 256);
    float sq = 0.0f;
    for (float x : out) {
      sq += x * x;
    }
    CHECK(std::fabs(std::sqrt(sq) - 1.0f) < 0.2f);
  }
}
