#include <ai/Base64.h>
#include <doctest/doctest.h>
#include <edgekernel/core/ai/ContentPartBuilder.h>
#include <edgekernel/core/ai/ContentPartType.h>

#include <vector>

namespace ai = ::edgekernel::core::ai;

TEST_CASE("ContentPartBuilder — fromText sets text part") {
  const auto part = ai::ContentPartBuilder::from_text("hello");
  CHECK(part.type == ai::ContentPartType::TEXT);
  REQUIRE(part.text.has_value());
  CHECK(*part.text == "hello");
  CHECK_FALSE(part.data.has_value());
  CHECK_FALSE(part.mime_type.has_value());
}

TEST_CASE("ContentPartBuilder — fromImageBytes base64-encodes payload") {
  const std::vector<int8_t> raw = {'f', 'o', 'o'};
  const auto part = ai::ContentPartBuilder::from_image_bytes(raw, "image/jpeg");
  CHECK(part.type == ai::ContentPartType::IMAGE);
  REQUIRE(part.data.has_value());
  REQUIRE(part.mime_type.has_value());
  CHECK(*part.mime_type == "image/jpeg");
  CHECK(*part.data == "Zm9v");
  CHECK_FALSE(part.text.has_value());
}

TEST_CASE("ContentPartBuilder — fromAudioBytes base64-encodes payload") {
  const std::vector<int8_t> raw = {0, 1, 2, 3};
  const auto part = ai::ContentPartBuilder::from_audio_bytes(raw, "audio/wav");
  CHECK(part.type == ai::ContentPartType::AUDIO);
  REQUIRE(part.data.has_value());
  CHECK(*part.mime_type == "audio/wav");
  CHECK(*part.data == "AAECAw==");
}

TEST_CASE("ContentPartBuilder — empty image bytes yields type-only part") {
  const std::vector<int8_t> empty;
  const auto part =
      ai::ContentPartBuilder::from_image_bytes(empty, "image/jpeg");
  CHECK(part.type == ai::ContentPartType::IMAGE);
  CHECK_FALSE(part.data.has_value());
  CHECK_FALSE(part.mime_type.has_value());
}

TEST_CASE("ContentPartBuilder — empty audio bytes yields type-only part") {
  const std::vector<int8_t> empty;
  const auto part =
      ai::ContentPartBuilder::from_audio_bytes(empty, "audio/wav");
  CHECK(part.type == ai::ContentPartType::AUDIO);
  CHECK_FALSE(part.data.has_value());
  CHECK_FALSE(part.mime_type.has_value());
}

TEST_CASE("ContentPartBuilder — empty mime yields type-only image part") {
  const std::vector<int8_t> raw = {'x'};
  const auto part = ai::ContentPartBuilder::from_image_bytes(raw, "");
  CHECK(part.type == ai::ContentPartType::IMAGE);
  CHECK_FALSE(part.data.has_value());
}

TEST_CASE("Base64 — round-trip encode and decode") {
  const std::vector<uint8_t> raw = {0, 1, 2, 3};
  const std::string enc = ai::base64Encode(raw);
  const std::vector<uint8_t> dec = ai::base64Decode(enc);
  CHECK(dec == raw);
}

TEST_CASE("Base64 — decode invalid input returns empty") {
  CHECK(ai::base64Decode("not!!!valid").empty());
}
