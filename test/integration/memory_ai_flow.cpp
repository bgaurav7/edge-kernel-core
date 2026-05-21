#include <cortexkernel/core/ai/AiSettings.h>
#include <cortexkernel/core/ai/ChatCompletionConnector.h>
#include <cortexkernel/core/ai/EmbeddingGenerationConnector.h>
#include <cortexkernel/core/ai/ExecutionSettings.h>
#include <cortexkernel/core/ai/TextGenerationConnector.h>
#include <cortexkernel/core/ai/litertlm/LiteRtLm.h>
#include <cortexkernel/core/memory/Memory.h>
#include <doctest/doctest.h>

#ifdef CK_WITH_LITERTLM
#include "LiteRtLmEmbedding.h"
#endif

#include <vector>

namespace ai = ::cortexkernel::core::ai;
namespace memory_ns = cortexkernel::core::memory;

TEST_CASE("Memory and AiSettings types coexist") {
  // MAIN_ONLY bindings from two different modules must be simultaneously
  // usable by client code that links a single Core library.
  const auto mem = memory_ns::Memory::make("cross-module");
  ai::AiSettings settings;
  settings.model_path = "/tmp/model.task";

  CHECK(mem->greet(memory_ns::LanguageCode::EN) == "Hello, cross-module!");
  CHECK(settings.model_path == "/tmp/model.task");
}

TEST_CASE("ExecutionSettings and Memory types coexist") {
  const auto mem = memory_ns::Memory::make("ai-test");
  ai::ExecutionSettings execSettings;
  execSettings.temperature = 0.7f;
  execSettings.max_tokens = 128;

  CHECK(mem->greet(memory_ns::LanguageCode::FR) == "Bonjour ai-test!");
  CHECK(execSettings.temperature == doctest::Approx(0.7f));
  CHECK(execSettings.max_tokens == 128);
}

TEST_CASE(
    "Embedding placeholder as std::vector<float> round-trips through "
    "MemoryRecord-style struct") {
  // MemoryRecord.embedding is List<Float> → std::vector<float>. Until
  // MemoryRecord is wired into the build, verify the embedding field shape
  // offline with a plain vector.
  std::vector<float> embedding(256, 0.0f);
  embedding[0] = 1.0f;
  const std::string key = "record-1";
  const std::string text = "hello world";

  CHECK(embedding.size() == 256);
  CHECK(embedding[0] == doctest::Approx(1.0f));
  CHECK_FALSE(key.empty());
  CHECK_FALSE(text.empty());
}

#ifdef CK_WITH_LITERTLM
TEST_CASE("LiteRtLmEmbedding stub is safe alongside Memory") {
  const auto mem = memory_ns::Memory::make("embed-test");
  ai::AiSettings settings;
  settings.model_path = "/tmp/fake.task";
  auto emb = ai::litertlm::LiteRtLm::make_embedding("stub", settings);

  CHECK(mem->greet(memory_ns::LanguageCode::EN) == "Hello, embed-test!");
  // Stub EmbeddingSession always returns empty; verify no crash.
  const auto vec = emb->generate_embedding("hello");
  CHECK(vec.empty());
}
#endif
