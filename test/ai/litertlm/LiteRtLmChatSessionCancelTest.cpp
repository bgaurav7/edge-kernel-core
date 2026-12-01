// Unit tests for LiteRtLmChatSession cancellation via cancel_active_stream().
//
// Cancellation test pyramid (LiteRT-LM):
// 1. LiteRtLmStreamingContext (this file, first TEST_SUITE)
//    - cancel(), CANCELLED chunk, idempotence, chunk suppression
// 2. LiteRtLmChatSession::cancel_active_stream (this file, second TEST_SUITE)
//    - idle session: no crash
//    - [optional] active stream: see harness in
//    LiteRtLmChatCompletionComponentTest.cpp
// 3. LiteRtLmChatCompletion::cancel (component)
//    - delegates to session_->cancel_active_stream()
// 4. CancelIntegrationTest.cpp (integration, requires LITERT_MODEL_PATH)
//    - Full path: connector.cancel() -> LiteRtLmChatCompletion::cancel()
//      -> LiteRtLmChatSession::cancel_active_stream()
//      -> LiteRtLmStreamingContext::cancel() -> CANCELLED + on_error

#include <doctest/doctest.h>

#ifdef LITEKERNEL_WITH_LITERTLM

#include <litekernel/core/ai/FinishReason.h>
#include <litekernel/core/ai/StreamingChunk.h>

#include <memory>

#include "LiteRtLmChatSession.h"
#include "LiteRtLmEngine.h"
#include "LiteRtLmEnginePool.h"
#include "LiteRtLmStreamingContext.h"
#include "runtime/engine/engine.h"
#include "testutil/FakeStreamingCallback.h"

namespace {

namespace ai = ::litekernel::core::ai;
namespace litertlm = ::litekernel::litertlm;

// Minimal Engine stub for session tests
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

std::shared_ptr<litertlm::LiteRtLmEngine> makeStubEngine() {
  litertlm::EngineConfig cfg;
  cfg.modelPath = "/fake/model.task";
  auto pool = std::make_shared<litertlm::LiteRtLmEnginePool>(
      litertlm::LiteRtLmEnginePoolConfig{},
      [](const litertlm::EngineConfig&)
          -> absl::StatusOr<std::unique_ptr<::litert::lm::Engine>> {
        return std::make_unique<MinimalFakeEngine>();
      });
  return std::make_shared<litertlm::LiteRtLmEngine>(cfg, pool);
}
}  // namespace

// ─────────────────────────────────────────────────────────────────────────────
// Helper: create a context with a fresh CountingStreamingCallback.
// ─────────────────────────────────────────────────────────────────────────────
static std::pair<std::shared_ptr<litertlm::LiteRtLmStreamingContext>,
                 std::shared_ptr<TestUtil::CountingStreamingCallback>>
makeContext() {
  auto listener = std::make_shared<TestUtil::CountingStreamingCallback>();
  auto ctx = std::make_shared<litertlm::LiteRtLmStreamingContext>(listener);
  return {ctx, listener};
}

TEST_SUITE("LiteRtLmStreamingContext — cancel() produces CANCELLED chunk") {
  TEST_CASE("cancel() produces CANCELLED finish_reason chunk then on_error") {
    auto [ctx, listener] = makeContext();
    ctx->cancel();

    CHECK(listener->chunk_count == 1);
    REQUIRE(listener->last_finish_reason.has_value());
    CHECK(listener->last_finish_reason.value() == ai::FinishReason::CANCELLED);
    CHECK(listener->error_count == 1);
    CHECK(listener->complete_count == 0);
  }

  TEST_CASE("cancel() is idempotent — second call is no-op") {
    auto [ctx, listener] = makeContext();
    ctx->cancel();
    ctx->cancel();  // terminated_ CAS prevents second fire

    CHECK(listener->chunk_count == 1);
    CHECK(listener->error_count == 1);
    CHECK(listener->complete_count == 0);
  }

  TEST_CASE("cancel() after on_complete — no second terminal") {
    auto [ctx, listener] = makeContext();
    // Fire on_complete first via EOS empty message.
    ctx->on_litert_chunk(::litert::lm::Message{});
    REQUIRE(listener->complete_count == 1);
    REQUIRE(ctx->is_terminated());

    ctx->cancel();  // must be no-op

    CHECK(listener->complete_count == 1);
    CHECK(listener->error_count == 0);
    CHECK(listener->chunk_count ==
          0);  // no CANCELLED chunk; already terminated
  }

  TEST_CASE("is_cancelled() returns true after cancel()") {
    auto [ctx, listener] = makeContext();
    CHECK(!ctx->is_cancelled());
    ctx->cancel();
    CHECK(ctx->is_cancelled());
  }

  TEST_CASE("is_terminated() returns true after cancel()") {
    auto [ctx, listener] = makeContext();
    CHECK(!ctx->is_terminated());
    ctx->cancel();
    CHECK(ctx->is_terminated());
  }

  TEST_CASE("weak_ptr expired after context shared_ptr is released") {
    // Simulates session's active_context_ lifecycle: context created,
    // shared_ptr released after terminal fires, weak_ptr.lock() returns
    // nullptr.
    auto listener = std::make_shared<TestUtil::CountingStreamingCallback>();
    std::weak_ptr<litertlm::LiteRtLmStreamingContext> weak;
    {
      auto ctx = std::make_shared<litertlm::LiteRtLmStreamingContext>(listener);
      weak = ctx;
      CHECK(weak.lock() != nullptr);
      ctx->on_litert_chunk(::litert::lm::Message{});  // EOS — fires on_complete
    }  // shared_ptr released
    // weak_ptr expired; cancel_active_stream() equivalent would be a no-op.
    CHECK(weak.lock() == nullptr);
  }

  TEST_CASE("cancel via weak_ptr — simulates cancel_active_stream()") {
    // Directly exercises the pattern used by cancel_active_stream().
    auto listener = std::make_shared<TestUtil::CountingStreamingCallback>();
    auto ctx = std::make_shared<litertlm::LiteRtLmStreamingContext>(listener);
    std::weak_ptr<litertlm::LiteRtLmStreamingContext> weak = ctx;

    // cancel_active_stream() pattern:
    if (auto locked = weak.lock()) locked->cancel();

    CHECK(listener->error_count == 1);
    CHECK(listener->chunk_count == 1);
    CHECK(listener->last_finish_reason.value() == ai::FinishReason::CANCELLED);
  }

  TEST_CASE("cancel via expired weak_ptr — no crash (idle connector)") {
    // Simulates cancel_active_stream() when no stream is active.
    std::weak_ptr<litertlm::LiteRtLmStreamingContext> weak;  // empty
    // Must not crash:
    if (auto locked = weak.lock()) locked->cancel();
    CHECK(true);  // reached without crash
  }

  TEST_CASE("cancel before first token — fires CANCELLED and stops") {
    auto [ctx, listener] = makeContext();
    // Simulate session claiming the slot and calling cancel immediately
    ctx->cancel();

    // Context is now cancelled. Incoming chunks should be ignored.
    ctx->on_litert_chunk(::litert::lm::Message{{"content", "Hello"}});

    CHECK(listener->chunk_count ==
          1);  // Only the CANCELLED finish reason chunk
    CHECK(listener->error_count == 1);
    CHECK(listener->complete_count == 0);
  }

  TEST_CASE("mid-generation cancel — stops further chunks") {
    auto [ctx, listener] = makeContext();

    ctx->on_litert_chunk(::litert::lm::Message{{"content", "Word 1"}});
    CHECK(listener->chunk_count == 1);

    ctx->cancel();
    CHECK(listener->chunk_count == 2);  // 1 + CANCELLED chunk

    // Subsequent chunk should be ignored
    ctx->on_litert_chunk(::litert::lm::Message{{"content", "Word 2"}});
    CHECK(listener->chunk_count == 2);
  }
}

TEST_SUITE("LiteRtLmChatSession — cancel_active_stream") {
  TEST_CASE("cancel_active_stream on idle session — no crash") {
    // Requires LITERT_MODEL_PATH for full E2E; see CancelIntegrationTest.cpp.
    auto engine = makeStubEngine();
    auto session = std::make_shared<litertlm::LiteRtLmChatSession>(engine);

    // No stream active, active_context_ is empty.
    // Must not crash or call any (non-existent) listeners.
    session->cancel_active_stream();
    CHECK(true);
  }
}

#endif  // LITEKERNEL_WITH_LITERTLM
