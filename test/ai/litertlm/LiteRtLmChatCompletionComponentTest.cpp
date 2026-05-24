#include <doctest/doctest.h>

#ifdef CK_WITH_LITERTLM

#include <cortexkernel/core/ai/ChatMessage.h>
#include <cortexkernel/core/ai/ErrorMessages.h>
#include <cortexkernel/core/ai/ConstrainedDecoding.h>
#include <cortexkernel/core/ai/ContentPart.h>
#include <cortexkernel/core/ai/ExecutionSettings.h>
#include <cortexkernel/core/ai/MetadataKeys.h>
#include <cortexkernel/core/ai/StreamingCallback.h>
#include <cortexkernel/core/ai/StreamingChunk.h>
#include <cortexkernel/core/ai/TokenUsage.h>

#include <atomic>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "LiteRtLmChatCompletion.h"
#include "LiteRtLmEngine.h"
#include "LiteRtLmEnginePool.h"
#include "testutil/LiteRtLmPoolTestHelpers.h"
#include "absl/status/status.h"
#include "absl/status/statusor.h"
#include "runtime/components/tokenizer.h"
#include "runtime/engine/engine.h"
#include "runtime/engine/engine_settings.h"
#include "testutil/FakeStreamingCallback.h"

namespace {

namespace ai = ::cortexkernel::core::ai;
namespace litertlm = ::cortexkernel::litertlm;
using Accel = ai::AiAccelerator;

// Minimal Engine stub — abort if inference methods are reached.
// Pool-level tests using CountingFailCreator never get this far.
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

// Creator that always returns NotFoundError. ensureLease() fails before
// GetEngineSettings() is ever called — safe to use with MinimalFakeEngine.
struct CountingFailCreator {
  std::atomic<int> count{0};

  litertlm::LiteRtLmEnginePool::EngineCreator make() {
    return litertlm::testutil::wrapEngineFactory(
        [this](const litertlm::EngineConfig&)
            -> absl::StatusOr<std::unique_ptr<::litert::lm::Engine>> {
          ++count;
          return absl::NotFoundError("no model in component test");
        });
  }
};

litertlm::EngineConfig minimalEngineConfig() {
  litertlm::EngineConfig cfg;
  cfg.modelPath = "/fake/model.task";
  cfg.accelerator = Accel::CPU;
  return cfg;
}

litertlm::LiteRtLmChatCompletion::Config chatConfig(bool enableVision = false) {
  litertlm::LiteRtLmChatCompletion::Config cfg;
  cfg.modelId = "test-model";
  cfg.engineConfig = minimalEngineConfig();
  cfg.engineConfig.enableVision = enableVision;
  return cfg;
}

std::shared_ptr<litertlm::LiteRtLmEngine> makeFailEngine(
    CountingFailCreator& cc) {
  auto pool = std::make_shared<litertlm::LiteRtLmEnginePool>(
      litertlm::LiteRtLmEnginePoolConfig{}, cc.make());
  return std::make_shared<litertlm::LiteRtLmEngine>(minimalEngineConfig(),
                                                    pool);
}

ai::ChatMessage makeTextMsg(ai::ChatRole role, const std::string& text) {
  ai::ContentPart part;
  part.type = ai::ContentPartType::TEXT;
  part.text = text;
  ai::ChatMessage msg;
  msg.role = role;
  msg.parts = {part};
  return msg;
}

ai::ChatMessage makeImageMsg(ai::ChatRole role) {
  ai::ContentPart part;
  part.type = ai::ContentPartType::IMAGE;
  part.data = "/fake/image.png";
  ai::ChatMessage msg;
  msg.role = role;
  msg.parts = {part};
  return msg;
}

ai::ExecutionSettings defaultSettings() { return ai::ExecutionSettings{}; }

}  // namespace

TEST_SUITE("LiteRtLmChatCompletion component") {
  TEST_CASE(
      "5.1 valid history reaches pool; failed load returns error, retried on "
      "second call") {
    CountingFailCreator cc;
    auto engine = makeFailEngine(cc);
    litertlm::LiteRtLmChatCompletion chat(chatConfig(), engine);

    std::vector<ai::ChatMessage> history = {
        makeTextMsg(ai::ChatRole::USER, "Hello")};

    auto result1 = chat.run_completion(history, defaultSettings());
    CHECK(!result1.metadata.empty());
    CHECK(cc.count.load() == 1);

    // Pool entry is UNLOADED after failed load — second call retries creator.
    auto result2 = chat.run_completion(history, defaultSettings());
    CHECK(!result2.metadata.empty());
    CHECK(cc.count.load() == 2);
  }

  TEST_CASE("5.2 SYSTEM-last message rejected before pool access") {
    CountingFailCreator cc;
    auto engine = makeFailEngine(cc);
    litertlm::LiteRtLmChatCompletion chat(chatConfig(), engine);

    // First call: valid USER history — reaches pool (count==1).
    std::vector<ai::ChatMessage> validHistory = {
        makeTextMsg(ai::ChatRole::USER, "Hello")};
    chat.run_completion(validHistory, defaultSettings());
    CHECK(cc.count.load() == 1);

    // Second call: SYSTEM-last — rejected before pool.
    std::vector<ai::ChatMessage> badHistory = {
        makeTextMsg(ai::ChatRole::SYSTEM, "You are a bot")};
    auto result = chat.run_completion(badHistory, defaultSettings());
    CHECK(cc.count.load() == 1);  // count must not change
    auto it = result.metadata.find(ai::MetadataKeys::ERROR);
    REQUIRE(it != result.metadata.end());
    CHECK(it->second.find("SYSTEM") != std::string::npos);
  }

  TEST_CASE(
      "5.3 varied history shapes both pass pre-pool validation and reach "
      "pool") {
    CountingFailCreator cc;
    auto engine = makeFailEngine(cc);
    litertlm::LiteRtLmChatCompletion chat(chatConfig(), engine);

    // History with leading SYSTEM + USER.
    std::vector<ai::ChatMessage> historyA = {
        makeTextMsg(ai::ChatRole::SYSTEM, "You are assistant A"),
        makeTextMsg(ai::ChatRole::USER, "Hello")};
    chat.run_completion(historyA, defaultSettings());
    CHECK(cc.count.load() == 1);

    // Different SYSTEM prefix — should also reach pool.
    std::vector<ai::ChatMessage> historyB = {
        makeTextMsg(ai::ChatRole::SYSTEM, "You are assistant B"),
        makeTextMsg(ai::ChatRole::USER, "Hi")};
    chat.run_completion(historyB, defaultSettings());
    CHECK(cc.count.load() == 2);
  }

  TEST_CASE(
      "5.4 streaming empty history fires on_error synchronously, no pool "
      "access") {
    CountingFailCreator cc;
    auto engine = makeFailEngine(cc);
    litertlm::LiteRtLmChatCompletion chat(chatConfig(), engine);

    auto listener = std::make_shared<TestUtil::CountingStreamingCallback>();

    // Empty history — pre-pool check fires synchronously inside
    // run_completion_streaming.
    chat.run_completion_streaming({}, defaultSettings(), listener);
    CHECK(listener->error_count.load() == 1);
    CHECK(listener->complete_count.load() == 0);
    CHECK(cc.count.load() == 0);  // pool never touched

    // Follow-up sync call with valid history does reach pool.
    std::vector<ai::ChatMessage> history = {
        makeTextMsg(ai::ChatRole::USER, "Hello")};
    chat.run_completion(history, defaultSettings());
    CHECK(cc.count.load() == 1);
  }

  TEST_CASE("5.5 constrained decoding setting passes pre-pool validation") {
    CountingFailCreator cc;
    auto engine = makeFailEngine(cc);
    litertlm::LiteRtLmChatCompletion chat(chatConfig(), engine);

    std::vector<ai::ChatMessage> history = {
        makeTextMsg(ai::ChatRole::USER, "Generate JSON")};

    ai::ExecutionSettings settings;
    settings.constrained_decoding = ai::ConstrainedDecoding{
        ai::ConstraintType::JSON_SCHEMA, R"({"type":"object"})"};

    auto result = chat.run_completion(history, settings);
    CHECK(cc.count.load() ==
          1);  // constrained_decoding did not block pre-pool checks
    CHECK(!result.metadata.empty());
  }

  TEST_CASE(
      "5.6 image stripped when vision unavailable — empty turn error code") {
    CountingFailCreator cc;
    auto engine = makeFailEngine(cc);
    // enableVision=false — engine reports visionAvailable()==false
    litertlm::LiteRtLmChatCompletion chat(chatConfig(false), engine);

    std::vector<ai::ChatMessage> history = {makeImageMsg(ai::ChatRole::USER)};

    auto result = chat.run_completion(history, defaultSettings());
    CHECK(cc.count.load() == 0);
    CHECK(result.metadata.at(ai::MetadataKeys::ERROR) ==
          ai::ErrorMessages::ALL_MESSAGE_CONTENT_STRIPPED);
    CHECK(result.metadata.at(ai::MetadataKeys::STRIPPED_VISION_TURNS) == "1");
  }

  TEST_CASE(
      "5.7 streaming: stripped image emits synchronous header chunk and strip "
      "error") {
    // A local listener that captures chunk metadata (CountingStreamingCallback
    // only stores text).
    struct MetadataListener final : public ai::StreamingCallback {
      std::vector<std::unordered_map<std::string, std::string>> chunk_metas;
      std::atomic<int> chunk_count{0};
      std::atomic<int> error_count{0};
      std::atomic<int> complete_count{0};
      std::string last_error;

      void on_chunk(const ai::StreamingChunk& chunk) override {
        chunk_metas.push_back(chunk.metadata);
        ++chunk_count;
      }
      void on_error(const std::string& msg) override {
        last_error = msg;
        ++error_count;
      }
      void on_complete(const std::optional<ai::TokenUsage>&) override {
        ++complete_count;
      }
    };

    CountingFailCreator cc;
    auto engine = makeFailEngine(cc);
    litertlm::LiteRtLmChatCompletion chat(chatConfig(false),
                                          engine);  // vision disabled

    auto listener = std::make_shared<MetadataListener>();
    // Image-only message will be stripped to empty parts.
    std::vector<ai::ChatMessage> history = {makeImageMsg(ai::ChatRole::USER)};

    chat.run_completion_streaming(history, defaultSettings(), listener);

    // 1. Header chunk with stripping metadata emitted synchronously.
    CHECK(listener->chunk_count.load() == 1);
    REQUIRE(listener->chunk_metas.size() == 1);
    CHECK(listener->chunk_metas[0].at(ai::MetadataKeys::STRIPPED_VISION_TURNS) ==
          "1");

    // 2. Synchronous strip error fires because history is empty after
    // stripping.
    CHECK(listener->error_count.load() == 1);
    CHECK(listener->last_error == ai::ErrorMessages::ALL_MESSAGE_CONTENT_STRIPPED);

    // 3. Pool never reached.
    CHECK(cc.count.load() == 0);
  }

  TEST_CASE(
      "5.8 cancel during streaming setup or wait — best-effort without model") {
    CountingFailCreator cc;
    auto engine = makeFailEngine(cc);
    litertlm::LiteRtLmChatCompletion chat(chatConfig(), engine);

    auto listener = std::make_shared<TestUtil::CountingStreamingCallback>();
    std::vector<ai::ChatMessage> history = {
        makeTextMsg(ai::ChatRole::USER, "Hello")};

    // Starts async setup path.
    chat.run_completion_streaming(history, defaultSettings(), listener);

    // Immediately cancel. This exercises the path from completion -> session ->
    // context. Since there's no model, the setup thread will likely still be in
    // ensureLease() or about to fail.
    chat.cancel();

    // Wait for the fail-creator or cancellation to finish.
    CHECK(listener->waitForTerminal());

    // Best-effort: ensure no crash and at least one error (either setup failure
    // or cancel).
    CHECK(listener->error_count.load() >= 1);
    if (listener->last_error.find("streaming cancelled") != std::string::npos) {
      // If cancel caught it, we might see the CANCELLED finish reason.
      if (listener->chunk_count.load() > 0) {
        CHECK(listener->last_finish_reason == ai::FinishReason::CANCELLED);
      }
    }
  }

}  // TEST_SUITE

#endif  // CK_WITH_LITERTLM
