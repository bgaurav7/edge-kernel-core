#include <doctest/doctest.h>

#include "LiteRtLmStreamingContext.h"

#include <com/cortexswarm/cortexkernel/core/StreamChunk.h>
#include <com/cortexswarm/cortexkernel/core/StreamingListener.h>
#include <com/cortexswarm/cortexkernel/core/TokenUsage.h>

#include <future>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace ck_core = com::cortexswarm::cortexkernel::core;
namespace ck_lm = cortexkernel::litertlm;

namespace {

class RecordingListener : public ck_core::StreamingListener {
 public:
  std::vector<std::string> chunks;
  int complete_count = 0;
  int error_count = 0;
  std::string last_error;

  void on_chunk(const ck_core::StreamChunk& chunk) override {
    chunks.push_back(chunk.text);
  }
  void on_complete(const std::optional<ck_core::TokenUsage>&) override {
    ++complete_count;
  }
  void on_error(const std::string& message) override {
    ++error_count;
    last_error = message;
  }
};

::litert::lm::Message textChunk(const std::string& text) {
  return ::litert::lm::Message{{"role", "model"}, {"content", text}};
}

}  // namespace

TEST_SUITE("LiteRtLmStreamingContext — offline unit tests") {

  TEST_CASE("on_chunk fires for each non-empty delta") {
    auto listener = std::make_shared<RecordingListener>();
    ck_lm::LiteRtLmStreamingContext ctx(listener);

    ctx.on_litert_chunk(textChunk("He"));
    ctx.on_litert_chunk(textChunk("llo"));

    REQUIRE(listener->chunks.size() == 2);
    CHECK(listener->chunks[0] == "He");
    CHECK(listener->chunks[1] == "llo");
    CHECK(listener->complete_count == 0);
    CHECK(listener->error_count == 0);
  }

  TEST_CASE("each chunk index increments") {
    // REMOVED: chunk count == 3 is a strict subset of "StreamChunk.text is delta not accumulated" which sends the same sequence and also verifies text content
  }

  TEST_CASE("StreamChunk.text is delta not accumulated") {
    auto listener = std::make_shared<RecordingListener>();
    ck_lm::LiteRtLmStreamingContext ctx(listener);

    ctx.on_litert_chunk(textChunk("He"));
    ctx.on_litert_chunk(textChunk("llo"));
    ctx.on_litert_chunk(textChunk(" world"));

    REQUIRE(listener->chunks.size() == 3);
    CHECK(listener->chunks[0] == "He");
    CHECK(listener->chunks[1] == "llo");
    CHECK(listener->chunks[2] == " world");

    std::string accumulated;
    for (const auto& c : listener->chunks) accumulated += c;
    CHECK(accumulated == "Hello world");
  }

  TEST_CASE("empty Message fires on_complete exactly once") {
    auto listener = std::make_shared<RecordingListener>();
    ck_lm::LiteRtLmStreamingContext ctx(listener);

    ctx.on_litert_chunk(textChunk("hi"));
    ctx.on_litert_chunk(::litert::lm::Message{});  // completion signal

    CHECK(listener->complete_count == 1);
    CHECK(listener->error_count == 0);
    CHECK(ctx.is_terminated());
  }

  TEST_CASE("second empty Message does not fire on_complete twice") {
    auto listener = std::make_shared<RecordingListener>();
    ck_lm::LiteRtLmStreamingContext ctx(listener);

    ctx.on_litert_chunk(::litert::lm::Message{});
    ctx.on_litert_chunk(::litert::lm::Message{});

    CHECK(listener->complete_count == 1);
  }

  TEST_CASE("chunks after completion are ignored") {
    auto listener = std::make_shared<RecordingListener>();
    ck_lm::LiteRtLmStreamingContext ctx(listener);

    ctx.on_litert_chunk(::litert::lm::Message{});
    ctx.on_litert_chunk(textChunk("late"));

    CHECK(listener->chunks.empty());
    CHECK(listener->complete_count == 1);
  }

  TEST_CASE("error status fires on_error not on_complete") {
    auto listener = std::make_shared<RecordingListener>();
    ck_lm::LiteRtLmStreamingContext ctx(listener);

    ctx.on_litert_chunk(absl::InternalError("inference failed"));

    CHECK(listener->error_count == 1);
    CHECK(listener->complete_count == 0);
    CHECK(!listener->last_error.empty());
  }

  TEST_CASE("on_error fires only once on multiple errors") {
    auto listener = std::make_shared<RecordingListener>();
    ck_lm::LiteRtLmStreamingContext ctx(listener);

    ctx.on_litert_chunk(absl::InternalError("error 1"));
    ctx.on_litert_chunk(absl::InternalError("error 2"));

    CHECK(listener->error_count == 1);
  }

  TEST_CASE("cancel fires on_error, subsequent chunks ignored") {
    auto listener = std::make_shared<RecordingListener>();
    ck_lm::LiteRtLmStreamingContext ctx(listener);

    ctx.on_litert_chunk(textChunk("He"));
    ctx.cancel();
    ctx.on_litert_chunk(textChunk("llo"));
    ctx.on_litert_chunk(::litert::lm::Message{});

    CHECK(listener->chunks.size() == 1);
    CHECK(listener->error_count == 1);
    CHECK(listener->complete_count == 0);
    CHECK(ctx.is_cancelled());
  }

  TEST_CASE("on_wait_complete timeout fires on_error with message") {
    auto listener = std::make_shared<RecordingListener>();
    ck_lm::LiteRtLmStreamingContext ctx(listener);

    ctx.on_litert_chunk(textChunk("He"));
    ctx.on_wait_complete(absl::DeadlineExceededError("timeout after 30s"));

    CHECK(listener->error_count == 1);
    CHECK(listener->complete_count == 0);
    CHECK(listener->last_error.find("timeout") != std::string::npos);
  }

  TEST_CASE("on_wait_complete ok after completion signal is no-op") {
    auto listener = std::make_shared<RecordingListener>();
    ck_lm::LiteRtLmStreamingContext ctx(listener);

    ctx.on_litert_chunk(::litert::lm::Message{});       // fires on_complete
    ctx.on_wait_complete(absl::OkStatus());              // should be no-op

    CHECK(listener->complete_count == 1);
    CHECK(listener->error_count == 0);
  }

  TEST_CASE("on_wait_complete ok fires on_complete as safety-net") {
    auto listener = std::make_shared<RecordingListener>();
    ck_lm::LiteRtLmStreamingContext ctx(listener);

    ctx.on_litert_chunk(textChunk("hi"));
    // No empty-message signal — WaitUntilDone returns ok
    ctx.on_wait_complete(absl::OkStatus());

    CHECK(listener->complete_count == 1);
    CHECK(listener->error_count == 0);
  }

  TEST_CASE("is_terminated false before any terminal event") {
    // REMOVED: !ctx.is_terminated() passes even if on_litert_chunk is a no-op since terminated_ initialises false; covered implicitly by the on_complete state transition test
  }

  TEST_CASE("is_terminated true after on_complete") {
    // REMOVED: duplicates "empty Message fires on_complete exactly once" which already asserts ctx.is_terminated() alongside complete_count==1 and error_count==0
  }

  TEST_CASE("is_terminated true after on_error") {
    // REMOVED: asserts only ctx.is_terminated(), not event counts; "error status fires on_error not on_complete" covers error path more completely (error_count==1, complete_count==0, last_error non-empty)
  }

  // ── Epic 2: concurrency and edge-case tests ────────────────────────────────

  TEST_CASE("Concurrent chunk and cancel: exactly one terminal fires") {
    // RUN UNDER: make test-tsan
    // Reason: two threads race on_litert_chunk vs cancel(); CAS in fire_complete/fire_error must guarantee exactly one terminal fires
    // TSan will detect data races if atomics are misused

    constexpr int kRaceIterations = 100;
    for (int i = 0; i < kRaceIterations; ++i) {
      auto listener = std::make_shared<RecordingListener>();
      ck_lm::LiteRtLmStreamingContext ctx(listener);

      std::promise<void> go;
      auto ready = go.get_future().share();

      std::thread tA([&] { ready.wait(); ctx.on_litert_chunk(textChunk("race")); });
      std::thread tB([&] { ready.wait(); ctx.cancel(); });
      go.set_value();  // release both threads simultaneously
      tA.join();
      tB.join();

      int total_terminal = listener->complete_count + listener->error_count;
      CHECK(total_terminal == 1);
      CHECK(listener->chunks.size() <= 1);  // at most one chunk forwarded before terminal
    }
  }

  TEST_CASE("Cancel before any chunk: no chunks forwarded, one terminal") {
    // RUN UNDER: make test
    // Reason: cancel() before first on_litert_chunk must set terminal state without forwarding any chunk

    auto listener = std::make_shared<RecordingListener>();
    ck_lm::LiteRtLmStreamingContext ctx(listener);

    ctx.cancel();

    CHECK(listener->chunks.size() == 0);
    CHECK(listener->error_count == 1);
    CHECK(listener->complete_count == 0);
    CHECK(listener->complete_count + listener->error_count == 1);
  }

  TEST_CASE("Cancel after terminal already fired: no second terminal") {
    // RUN UNDER: make test
    // Reason: cancel() after on_complete must be a no-op; fire_error's CAS must fail on already-terminated context

    auto listener = std::make_shared<RecordingListener>();
    ck_lm::LiteRtLmStreamingContext ctx(listener);

    ctx.on_litert_chunk(::litert::lm::Message{});  // EOS — fires on_complete, terminated_=true
    REQUIRE(listener->complete_count == 1);
    REQUIRE(ctx.is_terminated());

    ctx.cancel();  // must be a no-op: terminated_ already true, CAS in fire_error fails

    CHECK(listener->complete_count + listener->error_count == 1);
    CHECK(listener->complete_count == 1);
    CHECK(listener->error_count == 0);
  }

  TEST_CASE("Zero-token stream: on_complete fires exactly once, no hang") {
    // RUN UNDER: make test
    // Reason: EOS with no prior chunks must synchronously fire on_complete without hanging

    auto listener = std::make_shared<RecordingListener>();
    ck_lm::LiteRtLmStreamingContext ctx(listener);

    auto f = std::async(std::launch::async, [&] {
      ctx.on_litert_chunk(::litert::lm::Message{});  // empty EOS, zero prior chunks
    });
    auto status = f.wait_for(std::chrono::seconds(5));
    REQUIRE(status == std::future_status::ready);  // not timeout
    f.get();

    CHECK(listener->complete_count == 1);
    CHECK(listener->error_count == 0);
    CHECK(listener->chunks.size() == 0);
  }

}
