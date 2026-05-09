#include <doctest/doctest.h>

#ifdef CK_WITH_LITERTLM

#include "LiteRtLmResponsePostProcessor.h"

namespace ck = cortexkernel::litertlm;

TEST_SUITE("LiteRtLmResponsePostProcessor") {

  TEST_CASE("strips single think block") {
    auto r = ck::stripThinkBlocks("<think>\nhello\n</think>world", "<think>\n", "</think>");
    CHECK(r.text == "world");
    CHECK(r.thinking == "hello\n");
  }

  TEST_CASE("strips multiple think blocks") {
    auto r = ck::stripThinkBlocks(
        "<think>a</think>text1<think>b</think>text2",
        "<think>", "</think>");
    CHECK(r.text == "text1text2");
    CHECK(r.thinking == "ab");
  }

  TEST_CASE("no think blocks — unchanged") {
    auto r = ck::stripThinkBlocks("hello world", "<think>", "</think>");
    CHECK(r.text == "hello world");
    CHECK(r.thinking.empty());
  }

  TEST_CASE("unclosed think block — rest becomes thinking") {
    auto r = ck::stripThinkBlocks("before<think>unclosed content", "<think>", "</think>");
    CHECK(r.text == "before");
    CHECK(r.thinking == "unclosed content");
  }

  TEST_CASE("empty startToken — no stripping") {
    auto r = ck::stripThinkBlocks("<think>x</think>", "", "</think>");
    CHECK(r.text == "<think>x</think>");
    CHECK(r.thinking.empty());
  }

  TEST_CASE("empty endToken — no stripping") {
    auto r = ck::stripThinkBlocks("<think>x</think>", "<think>", "");
    CHECK(r.text == "<think>x</think>");
    CHECK(r.thinking.empty());
  }

  TEST_CASE("text before and after") {
    auto r = ck::stripThinkBlocks("prefix<think>thought</think>suffix", "<think>", "</think>");
    CHECK(r.text == "prefixsuffix");
    CHECK(r.thinking == "thought");
  }

  TEST_CASE("empty input") {
    auto r = ck::stripThinkBlocks("", "<think>", "</think>");
    CHECK(r.text.empty());
    CHECK(r.thinking.empty());
  }

  TEST_CASE("Qwen3 newline-prefixed token") {
    auto r = ck::stripThinkBlocks(
        "<think>\nstep1\nstep2\n</think>The answer is 42.",
        "<think>\n", "</think>");
    CHECK(r.text == "The answer is 42.");
    CHECK(r.thinking == "step1\nstep2\n");
  }

  TEST_CASE("leaked think block when thinking disabled — text clean, thinking populated") {
    // enable_thinking=false but GPU backend emitted tokens anyway.
    // stripThinkBlocks is called by the fallback path; result must be clean.
    auto r = ck::stripThinkBlocks(
        "<think>\nOkay, the user wants the capital of France.\n</think>Paris",
        "<think>\n", "</think>");
    CHECK(r.text == "Paris");
    CHECK(r.thinking == "Okay, the user wants the capital of France.\n");
  }

  TEST_CASE("no leaked tokens when thinking disabled — text unchanged, thinking absent") {
    // enable_thinking=false and backend correctly suppressed tokens.
    // hasLeakedTokens=false so stripThinkBlocks is never called; raw text passes through.
    auto r = ck::stripThinkBlocks("Paris", "<think>\n", "</think>");
    CHECK(r.text == "Paris");
    CHECK(r.thinking.empty());
  }
}

#endif  // CK_WITH_LITERTLM
