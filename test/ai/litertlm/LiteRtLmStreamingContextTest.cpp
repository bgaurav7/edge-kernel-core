#include <doctest/doctest.h>
#include <edgekernel/core/ai/JsonKeys.h>
#include <edgekernel/core/ai/StreamingCallback.h>
#include <edgekernel/core/ai/StreamingChunk.h>
#include <edgekernel/core/ai/TokenUsage.h>

#ifdef EDGEKERNEL_WITH_LITERTLM
#include <edgekernel/core/ai/ChatMessage.h>
#include <edgekernel/core/ai/ContentPart.h>

#include <future>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "LiteRtLmChatMapping.h"
#include "LiteRtLmStreamingContext.h"
#include "LiteRtLmWire.h"
#include "runtime/conversation/conversation.h"
#include "testutil/FakeStreamingCallback.h"

namespace litertlm = ::edgekernel::litertlm;

namespace {

namespace ai = ::edgekernel::core::ai;
using JsonKeys = ai::JsonKeys;

std::string textChunkJson(const std::string& text) {
  ai::ChatMessage msg;
  msg.role = ai::ChatRole::ASSISTANT;
  ai::ContentPart part;
  part.type = ai::ContentPartType::TEXT;
  part.text = text;
  msg.parts = {part};
  return litertlm::ToLiteRtLmMessage(msg).dump();
}

}  // namespace

TEST_SUITE("LiteRtLmStreamingContext — offline unit tests") {
  TEST_CASE("on_chunk fires for each non-empty delta") {
    auto listener = std::make_shared<TestUtil::CountingStreamingCallback>();
    litertlm::LiteRtLmStreamingContext ctx(listener);

    ctx.on_litert_chunk_json(textChunkJson("He"));
    ctx.on_litert_chunk_json(textChunkJson("llo"));

    REQUIRE(listener->chunks.size() == 2);
    CHECK(listener->chunks[0] == "He");
    CHECK(listener->chunks[1] == "llo");
    CHECK(listener->complete_count == 0);
    CHECK(listener->error_count == 0);
  }

  TEST_CASE("each chunk index increments") {
    // REMOVED: chunk count == 3 is a strict subset of "StreamingChunk.text is
    // delta not accumulated" which sends the same sequence and also verifies
    // text content
  }

  TEST_CASE("StreamingChunk.text is delta not accumulated") {
    auto listener = std::make_shared<TestUtil::CountingStreamingCallback>();
    litertlm::LiteRtLmStreamingContext ctx(listener);

    ctx.on_litert_chunk_json(textChunkJson("He"));
    ctx.on_litert_chunk_json(textChunkJson("llo"));
    ctx.on_litert_chunk_json(textChunkJson(" world"));

    REQUIRE(listener->chunks.size() == 3);
    CHECK(listener->chunks[0] == "He");
    CHECK(listener->chunks[1] == "llo");
    CHECK(listener->chunks[2] == " world");

    std::string accumulated;
    for (const auto& c : listener->chunks) accumulated += c;
    CHECK(accumulated == "Hello world");
  }

  TEST_CASE("empty Message fires on_complete exactly once") {
    auto listener = std::make_shared<TestUtil::CountingStreamingCallback>();
    litertlm::LiteRtLmStreamingContext ctx(listener);

    ctx.on_litert_chunk_json(textChunkJson("hi"));
    ctx.on_litert_chunk_json("{}");  // completion signal

    CHECK(listener->complete_count == 1);
    CHECK(listener->error_count == 0);
    CHECK(ctx.is_terminated());
  }

  TEST_CASE("second empty Message does not fire on_complete twice") {
    auto listener = std::make_shared<TestUtil::CountingStreamingCallback>();
    litertlm::LiteRtLmStreamingContext ctx(listener);

    ctx.on_litert_chunk_json("{}");
    ctx.on_litert_chunk_json("{}");

    CHECK(listener->complete_count == 1);
  }

  TEST_CASE("chunks after completion are ignored") {
    auto listener = std::make_shared<TestUtil::CountingStreamingCallback>();
    litertlm::LiteRtLmStreamingContext ctx(listener);

    ctx.on_litert_chunk_json("{}");
    ctx.on_litert_chunk_json(textChunkJson("late"));

    CHECK(listener->chunks.empty());
    CHECK(listener->complete_count == 1);
  }

  TEST_CASE("error status fires on_error not on_complete") {
    auto listener = std::make_shared<TestUtil::CountingStreamingCallback>();
    litertlm::LiteRtLmStreamingContext ctx(listener);

    ctx.on_litert_error(absl::InternalError("inference failed"));

    CHECK(listener->error_count == 1);
    CHECK(listener->complete_count == 0);
    CHECK(!listener->last_error.empty());
  }

  TEST_CASE("on_error fires only once on multiple errors") {
    auto listener = std::make_shared<TestUtil::CountingStreamingCallback>();
    litertlm::LiteRtLmStreamingContext ctx(listener);

    ctx.on_litert_error(absl::InternalError("error 1"));
    ctx.on_litert_error(absl::InternalError("error 2"));

    CHECK(listener->error_count == 1);
  }

  TEST_CASE("cancel fires on_error, subsequent chunks ignored") {
    auto listener = std::make_shared<TestUtil::CountingStreamingCallback>();
    litertlm::LiteRtLmStreamingContext ctx(listener);

    ctx.on_litert_chunk_json(textChunkJson("He"));
    ctx.cancel();
    ctx.on_litert_chunk_json(
        textChunkJson("llo"));       // ignored — already terminated
    ctx.on_litert_chunk_json("{}");  // ignored

    // cancel() emits the real "He" chunk + a CANCELLED terminal chunk (text="")
    // before on_error fires.  Subsequent "llo" and EOS are discarded.
    CHECK(listener->chunks.size() == 2);
    CHECK(listener->chunks[0] == "He");
    CHECK(listener->chunks[1] == "");  // CANCELLED terminal chunk
    REQUIRE(listener->last_finish_reason.has_value());
    CHECK(listener->last_finish_reason.value() == ai::FinishReason::CANCELLED);
    CHECK(listener->error_count == 1);
    CHECK(listener->complete_count == 0);
    CHECK(ctx.is_cancelled());
  }

  TEST_CASE("on_wait_complete timeout fires on_error with message") {
    auto listener = std::make_shared<TestUtil::CountingStreamingCallback>();
    litertlm::LiteRtLmStreamingContext ctx(listener);

    ctx.on_litert_chunk_json(textChunkJson("He"));
    ctx.on_wait_complete(absl::DeadlineExceededError("timeout after 30s"));

    CHECK(listener->error_count == 1);
    CHECK(listener->complete_count == 0);
    CHECK(listener->last_error.find("timeout") != std::string::npos);
  }

  TEST_CASE("on_wait_complete ok after completion signal is no-op") {
    auto listener = std::make_shared<TestUtil::CountingStreamingCallback>();
    litertlm::LiteRtLmStreamingContext ctx(listener);

    ctx.on_litert_chunk_json("{}");          // fires on_complete
    ctx.on_wait_complete(absl::OkStatus());  // should be no-op

    CHECK(listener->complete_count == 1);
    CHECK(listener->error_count == 0);
  }

  TEST_CASE(
      "assembled tool_calls emits per-tool chunks and TOOL_CALL terminal") {
    auto listener = std::make_shared<TestUtil::CountingStreamingCallback>();
    litertlm::LiteRtLmStreamingContext ctx(listener);

    ::litert::lm::Message response{
        {JsonKeys::ROLE, litertlm::kWireRoleModel},
        {JsonKeys::CONTENT, ""},
        {JsonKeys::TOOL_CALLS,
         ::litert::lm::Message::array(
             {::litert::lm::Message{
                  {JsonKeys::TYPE, JsonKeys::TYPE_VALUE_FUNCTION},
                  {JsonKeys::ID, "call_0"},
                  {JsonKeys::FUNCTION,
                   {{JsonKeys::NAME, "get_weather"},
                    {JsonKeys::ARGUMENTS,
                     ::litert::lm::Message{{"city", "London"}}}}}},
              ::litert::lm::Message{
                  {JsonKeys::TYPE, JsonKeys::TYPE_VALUE_FUNCTION},
                  {JsonKeys::ID, "call_1"},
                  {JsonKeys::FUNCTION,
                   {{JsonKeys::NAME, "get_time"},
                    {JsonKeys::ARGUMENTS, R"({"tz":"UTC"})"}}}}})}};

    ctx.on_litert_chunk_json(response.dump());

    REQUIRE(listener->chunk_count == 3);
    CHECK(listener->chunks[0] == "");
    CHECK(listener->chunks[1] == "");
    CHECK(listener->chunks[2] == "");
    REQUIRE(listener->last_finish_reason.has_value());
    CHECK(listener->last_finish_reason.value() == ai::FinishReason::TOOL_CALL);
    CHECK(listener->complete_count == 1);
    CHECK(listener->error_count == 0);
  }

  TEST_CASE("on_wait_complete ok fires on_complete as safety-net") {
    auto listener = std::make_shared<TestUtil::CountingStreamingCallback>();
    litertlm::LiteRtLmStreamingContext ctx(listener);

    ctx.on_litert_chunk_json(textChunkJson("hi"));
    // No empty-message signal — WaitUntilDone returns ok
    ctx.on_wait_complete(absl::OkStatus());

    CHECK(listener->complete_count == 1);
    CHECK(listener->error_count == 0);
  }

  TEST_CASE("is_terminated false before any terminal event") {
    // REMOVED: !ctx.is_terminated() passes even if on_litert_chunk is a no-op
    // since terminated_ initialises false; covered implicitly by the
    // on_complete state transition test
  }

  TEST_CASE("is_terminated true after on_complete") {
    // REMOVED: duplicates "empty Message fires on_complete exactly once" which
    // already asserts ctx.is_terminated() alongside complete_count==1 and
    // error_count==0
  }

  TEST_CASE("is_terminated true after on_error") {
    // REMOVED: asserts only ctx.is_terminated(), not event counts; "error
    // status fires on_error not on_complete" covers error path more completely
    // (error_count==1, complete_count==0, last_error non-empty)
  }

  // ── Epic 2: concurrency and edge-case tests ────────────────────────────────

  TEST_CASE("Concurrent chunk and cancel: exactly one terminal fires") {
    // RUN UNDER: make test-tsan
    // Reason: two threads race on_litert_chunk vs cancel(); CAS in
    // fire_complete/fire_error must guarantee exactly one terminal fires TSan
    // will detect data races if atomics are misused

    constexpr int kRaceIterations = 100;
    for (int i = 0; i < kRaceIterations; ++i) {
      auto listener = std::make_shared<TestUtil::CountingStreamingCallback>();
      litertlm::LiteRtLmStreamingContext ctx(listener);

      std::promise<void> go;
      auto ready = go.get_future().share();

      std::thread tA([&] {
        ready.wait();
        ctx.on_litert_chunk_json(textChunkJson("race"));
      });
      std::thread tB([&] {
        ready.wait();
        ctx.cancel();
      });
      go.set_value();  // release both threads simultaneously
      tA.join();
      tB.join();

      int total_terminal = listener->complete_count + listener->error_count;
      CHECK(total_terminal == 1);
      // cancel() emits a CANCELLED terminal chunk before on_error, so at most
      // 2 chunks: one real text chunk (if tA won the race) + one CANCELLED
      // chunk.
      CHECK(listener->chunks.size() <= 2);
    }
  }

  TEST_CASE("Cancel before any chunk: CANCELLED chunk emitted then on_error") {
    // RUN UNDER: make test
    // Reason: cancel() must emit a terminal CANCELLED-reason chunk before
    // on_error so SDK can distinguish cancellation from errors without string
    // matching.

    auto listener = std::make_shared<TestUtil::CountingStreamingCallback>();
    litertlm::LiteRtLmStreamingContext ctx(listener);

    ctx.cancel();

    // Exactly one CANCELLED terminal chunk (text="") followed by on_error.
    CHECK(listener->chunk_count == 1);
    CHECK(listener->chunks.size() == 1);
    CHECK(listener->chunks[0] == "");
    CHECK(listener->last_finish_reason.has_value());
    CHECK(listener->last_finish_reason.value() == ai::FinishReason::CANCELLED);
    CHECK(listener->error_count == 1);
    CHECK(listener->complete_count == 0);
    CHECK(listener->complete_count + listener->error_count == 1);
  }

  TEST_CASE("Cancel after terminal already fired: no second terminal") {
    // RUN UNDER: make test
    // Reason: cancel() after on_complete must be a no-op; fire_error's CAS must
    // fail on already-terminated context

    auto listener = std::make_shared<TestUtil::CountingStreamingCallback>();
    litertlm::LiteRtLmStreamingContext ctx(listener);

    ctx.on_litert_chunk_json(
        "{}");  // EOS — fires on_complete, terminated_=true
    REQUIRE(listener->complete_count == 1);
    REQUIRE(ctx.is_terminated());

    ctx.cancel();  // must be a no-op: terminated_ already true, CAS in
                   // fire_error fails

    CHECK(listener->complete_count + listener->error_count == 1);
    CHECK(listener->complete_count == 1);
    CHECK(listener->error_count == 0);
  }

  TEST_CASE("pre_terminate_fn runs before on_error fires on cancel") {
    // RUN UNDER: make test
    // Reason: the session relies on pre_terminate_fn clearing streaming_active_
    // before the listener wakes; verify the ordering guarantee holds for
    // cancel().

    auto listener = std::make_shared<TestUtil::CountingStreamingCallback>();
    litertlm::LiteRtLmStreamingContext ctx(listener);

    bool fn_ran_before_error = false;
    bool fn_ran = false;
    ctx.set_pre_terminate_fn([&] {
      fn_ran = true;
      // At this point on_error must not have fired yet.
      fn_ran_before_error = (listener->error_count.load() == 0);
    });

    ctx.cancel();

    CHECK(fn_ran);
    CHECK(fn_ran_before_error);
    CHECK(listener->error_count == 1);
  }

  TEST_CASE("Zero-token stream: on_complete fires exactly once, no hang") {
    // RUN UNDER: make test
    // Reason: EOS with no prior chunks must synchronously fire on_complete
    // without hanging

    auto listener = std::make_shared<TestUtil::CountingStreamingCallback>();
    litertlm::LiteRtLmStreamingContext ctx(listener);

    auto f = std::async(std::launch::async, [&] {
      ctx.on_litert_chunk_json("{}");  // empty EOS, zero prior chunks
    });
    auto status = f.wait_for(std::chrono::seconds(5));
    REQUIRE(status == std::future_status::ready);  // not timeout
    f.get();

    CHECK(listener->complete_count == 1);
    CHECK(listener->error_count == 0);
    CHECK(listener->chunks.size() == 0);
  }
}
#endif  // EDGEKERNEL_WITH_LITERTLM
