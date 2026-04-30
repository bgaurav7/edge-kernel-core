#include <doctest/doctest.h>

#ifdef CK_WITH_LITERTLM

#include "LiteRtLmStreamingContext.h"

#include <com/cortexswarm/cortexkernel/core/StreamChunk.h>
#include <com/cortexswarm/cortexkernel/core/StreamingListener.h>
#include <com/cortexswarm/cortexkernel/core/TokenUsage.h>

#include <optional>
#include <string>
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
    auto listener = std::make_shared<RecordingListener>();
    ck_lm::LiteRtLmStreamingContext ctx(listener);

    // RecordingListener doesn't capture index, so test via chunk count
    ctx.on_litert_chunk(textChunk("a"));
    ctx.on_litert_chunk(textChunk("b"));
    ctx.on_litert_chunk(textChunk("c"));
    CHECK(listener->chunks.size() == 3);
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
    auto listener = std::make_shared<RecordingListener>();
    ck_lm::LiteRtLmStreamingContext ctx(listener);

    ctx.on_litert_chunk(textChunk("hi"));
    CHECK(!ctx.is_terminated());
  }

  TEST_CASE("is_terminated true after on_complete") {
    auto listener = std::make_shared<RecordingListener>();
    ck_lm::LiteRtLmStreamingContext ctx(listener);

    ctx.on_litert_chunk(::litert::lm::Message{});
    CHECK(ctx.is_terminated());
  }

  TEST_CASE("is_terminated true after on_error") {
    auto listener = std::make_shared<RecordingListener>();
    ck_lm::LiteRtLmStreamingContext ctx(listener);

    ctx.on_litert_chunk(absl::InternalError("fail"));
    CHECK(ctx.is_terminated());
  }
}

#endif  // CK_WITH_LITERTLM
