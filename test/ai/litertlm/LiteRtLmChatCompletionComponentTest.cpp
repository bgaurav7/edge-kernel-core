#include <doctest/doctest.h>

#ifdef CK_WITH_LITERTLM

#include "LiteRtLmChatCompletion.h"
#include "LiteRtLmEngine.h"
#include "LiteRtLmEnginePool.h"

#include "runtime/engine/engine.h"
#include "runtime/engine/engine_settings.h"
#include "runtime/components/tokenizer.h"

#include <com/cortexswarm/cortexkernel/core/ChatMessage.h>
#include <com/cortexswarm/cortexkernel/core/ChatRole.h>
#include <com/cortexswarm/cortexkernel/core/ContentPart.h>
#include <com/cortexswarm/cortexkernel/core/ContentPartType.h>
#include <com/cortexswarm/cortexkernel/core/ConstrainedDecoding.h>
#include <com/cortexswarm/cortexkernel/core/ConstraintType.h>
#include <com/cortexswarm/cortexkernel/core/ExecutionSettings.h>
#include <com/cortexswarm/cortexkernel/core/StreamingListener.h>
#include <com/cortexswarm/cortexkernel/core/StreamChunk.h>
#include <com/cortexswarm/cortexkernel/core/TokenUsage.h>

#include "absl/status/status.h"
#include "absl/status/statusor.h"

#include <atomic>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace {

namespace ck = cortexkernel::litertlm;
namespace core = com::cortexswarm::cortexkernel::core;
using Accel = com::cortexswarm::cortexkernel::ai::litertlm::LiteRtLmAccelerator;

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
  absl::StatusOr<::litert::lm::AudioExecutorProperties> GetAudioExecutorProperties()
      const override {
    return absl::UnimplementedError("fake");
  }
  absl::StatusOr<::litert::lm::VisionExecutorProperties> GetVisionExecutorProperties()
      const override {
    return absl::UnimplementedError("fake");
  }
};

// Creator that always returns NotFoundError. ensureLease() fails before
// GetEngineSettings() is ever called — safe to use with MinimalFakeEngine.
struct CountingFailCreator {
  std::atomic<int> count{0};

  ck::LiteRtLmEnginePool::EngineCreator make() {
    return [this](const ck::EngineConfig&)
               -> absl::StatusOr<std::unique_ptr<::litert::lm::Engine>> {
      ++count;
      return absl::NotFoundError("no model in component test");
    };
  }
};

// Listener that records callback types for streaming assertions.
struct RecordingListener final : public core::StreamingListener {
  std::atomic<int> chunk_count{0};
  std::atomic<int> complete_count{0};
  std::atomic<int> error_count{0};

  void on_chunk(const core::StreamChunk&) override { ++chunk_count; }
  void on_complete(const std::optional<core::TokenUsage>&) override { ++complete_count; }
  void on_error(const std::string&) override { ++error_count; }
};

ck::EngineConfig minimalEngineConfig() {
  ck::EngineConfig cfg;
  cfg.modelPath = "/fake/model.task";
  cfg.accelerator = Accel::CPU;
  return cfg;
}

ck::LiteRtLmChatCompletion::Config chatConfig(bool enableVision = false) {
  ck::LiteRtLmChatCompletion::Config cfg;
  cfg.modelId = "test-model";
  cfg.engineConfig = minimalEngineConfig();
  cfg.engineConfig.enableVision = enableVision;
  return cfg;
}

std::shared_ptr<ck::LiteRtLmEngine> makeFailEngine(CountingFailCreator& cc) {
  auto pool = std::make_shared<ck::LiteRtLmEnginePool>(
      ck::LiteRtLmEnginePoolConfig{}, cc.make());
  return std::make_shared<ck::LiteRtLmEngine>(minimalEngineConfig(), pool);
}

core::ChatMessage makeTextMsg(core::ChatRole role, const std::string& text) {
  core::ContentPart part;
  part.type = core::ContentPartType::TEXT;
  part.text = text;
  core::ChatMessage msg;
  msg.role = role;
  msg.parts = {part};
  return msg;
}

core::ChatMessage makeImageMsg(core::ChatRole role) {
  core::ContentPart part;
  part.type = core::ContentPartType::IMAGE;
  part.image_url = "/fake/image.png";
  core::ChatMessage msg;
  msg.role = role;
  msg.parts = {part};
  return msg;
}

core::ExecutionSettings defaultSettings() {
  return core::ExecutionSettings{};
}

}  // namespace

TEST_SUITE("LiteRtLmChatCompletion component") {

  TEST_CASE("5.1 valid history reaches pool; failed load returns error, retried on second call") {
    CountingFailCreator cc;
    auto engine = makeFailEngine(cc);
    ck::LiteRtLmChatCompletion chat(chatConfig(), engine);

    std::vector<core::ChatMessage> history = {
        makeTextMsg(core::ChatRole::USER, "Hello")};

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
    ck::LiteRtLmChatCompletion chat(chatConfig(), engine);

    // First call: valid USER history — reaches pool (count==1).
    std::vector<core::ChatMessage> validHistory = {
        makeTextMsg(core::ChatRole::USER, "Hello")};
    chat.run_completion(validHistory, defaultSettings());
    CHECK(cc.count.load() == 1);

    // Second call: SYSTEM-last — rejected before pool.
    std::vector<core::ChatMessage> badHistory = {
        makeTextMsg(core::ChatRole::SYSTEM, "You are a bot")};
    auto result = chat.run_completion(badHistory, defaultSettings());
    CHECK(cc.count.load() == 1);  // count must not change
    auto it = result.metadata.find("error");
    REQUIRE(it != result.metadata.end());
    CHECK(it->second.find("SYSTEM") != std::string::npos);
  }

  TEST_CASE("5.3 varied history shapes both pass pre-pool validation and reach pool") {
    CountingFailCreator cc;
    auto engine = makeFailEngine(cc);
    ck::LiteRtLmChatCompletion chat(chatConfig(), engine);

    // History with leading SYSTEM + USER.
    std::vector<core::ChatMessage> historyA = {
        makeTextMsg(core::ChatRole::SYSTEM, "You are assistant A"),
        makeTextMsg(core::ChatRole::USER, "Hello")};
    chat.run_completion(historyA, defaultSettings());
    CHECK(cc.count.load() == 1);

    // Different SYSTEM prefix — should also reach pool.
    std::vector<core::ChatMessage> historyB = {
        makeTextMsg(core::ChatRole::SYSTEM, "You are assistant B"),
        makeTextMsg(core::ChatRole::USER, "Hi")};
    chat.run_completion(historyB, defaultSettings());
    CHECK(cc.count.load() == 2);
  }

  TEST_CASE("5.4 streaming empty history fires on_error synchronously, no pool access") {
    CountingFailCreator cc;
    auto engine = makeFailEngine(cc);
    ck::LiteRtLmChatCompletion chat(chatConfig(), engine);

    auto listener = std::make_shared<RecordingListener>();

    // Empty history — pre-pool check fires synchronously inside run_completion_streaming.
    chat.run_completion_streaming({}, defaultSettings(), listener);
    CHECK(listener->error_count.load() == 1);
    CHECK(listener->complete_count.load() == 0);
    CHECK(cc.count.load() == 0);  // pool never touched

    // Follow-up sync call with valid history does reach pool.
    std::vector<core::ChatMessage> history = {
        makeTextMsg(core::ChatRole::USER, "Hello")};
    chat.run_completion(history, defaultSettings());
    CHECK(cc.count.load() == 1);
  }

  TEST_CASE("5.5 constrained decoding setting passes pre-pool validation") {
    CountingFailCreator cc;
    auto engine = makeFailEngine(cc);
    ck::LiteRtLmChatCompletion chat(chatConfig(), engine);

    std::vector<core::ChatMessage> history = {
        makeTextMsg(core::ChatRole::USER, "Generate JSON")};

    core::ExecutionSettings settings;
    settings.constrained_decoding = core::ConstrainedDecoding{
        core::ConstraintType::JSON_SCHEMA, R"({"type":"object"})"};

    auto result = chat.run_completion(history, settings);
    CHECK(cc.count.load() == 1);  // constrained_decoding did not block pre-pool checks
    CHECK(!result.metadata.empty());
  }

  TEST_CASE("5.6 image message rejected when vision disabled in config") {
    CountingFailCreator cc;
    auto engine = makeFailEngine(cc);
    // enableVision=false
    ck::LiteRtLmChatCompletion chat(chatConfig(false), engine);

    std::vector<core::ChatMessage> history = {makeImageMsg(core::ChatRole::USER)};

    auto result = chat.run_completion(history, defaultSettings());
    CHECK(cc.count.load() == 0);  // multimodal validation fires before pool
    auto it = result.metadata.find("error");
    REQUIRE(it != result.metadata.end());
    CHECK(it->second.find("enableVision") != std::string::npos);
  }

}  // TEST_SUITE

#endif  // CK_WITH_LITERTLM
