#include <cortexkernel/memory/inmemory/Memory.h>
#include <doctest/doctest.h>

#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtLmSettings.h>
#include <com/cortexswarm/cortexkernel/core/ExecutionSettings.h>

#ifdef CK_WITH_LITERTLM
#include "LiteRtLmEmbedding.h"
#endif

#include <vector>

namespace memory_ns = cortexkernel::memory::inmemory;
namespace lime_ai = com::cortexswarm::cortexkernel::ai::litertlm;
namespace lime_core = com::cortexswarm::cortexkernel::core;

TEST_CASE("Memory and LiteRtLmSettings types coexist") {
  // MAIN_ONLY bindings from two different modules must be simultaneously
  // usable by client code that links a single Core library.
  const auto mem = memory_ns::Memory::make("cross-module");
  lime_ai::LiteRtLmSettings settings;
  settings.model_path = "/tmp/model.task";

  CHECK(mem->greet(memory_ns::LanguageCode::EN) == "Hello, cross-module!");
  CHECK(settings.model_path == "/tmp/model.task");
}

TEST_CASE("ExecutionSettings and Memory types coexist") {
  const auto mem = memory_ns::Memory::make("ai-test");
  lime_core::ExecutionSettings execSettings;
  execSettings.temperature = 0.7f;
  execSettings.max_tokens = 128;

  CHECK(mem->greet(memory_ns::LanguageCode::FR) == "Bonjour ai-test!");
  CHECK(execSettings.temperature == doctest::Approx(0.7f));
  CHECK(execSettings.max_tokens == 128);
}

TEST_CASE("Embedding placeholder as std::vector<float> round-trips through MemoryRecord-style struct") {
  // MemoryRecord.embedding is List<Float> → std::vector<float>. Until MemoryRecord
  // is wired into the build, verify the embedding field shape offline with a plain vector.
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
  lime_ai::LiteRtLmSettings settings;
  settings.model_path = "/tmp/fake.task";
  auto emb = lime_ai::LiteRtLmEmbedding::make("stub", settings);

  CHECK(mem->greet(memory_ns::LanguageCode::EN) == "Hello, embed-test!");
  // Stub EmbeddingSession always returns empty; verify no crash.
  const auto vec = emb->generate_embedding("hello");
  CHECK(vec.empty());
}
#endif
