#include <doctest/doctest.h>

#ifdef EDGEKERNEL_WITH_LITERTLM

#include <edgekernel/core/ai/ChatMessage.h>
#include <edgekernel/core/ai/ContentPart.h>
#include <edgekernel/core/ai/ContentPartBuilder.h>
#include <edgekernel/core/ai/MetadataKeys.h>
#include <edgekernel/core/ai/MetadataValues.h>

#include "LiteRtLmModalityStripping.h"

namespace {

namespace ai = ::edgekernel::core::ai;
namespace litertlm = ::edgekernel::litertlm;

ai::ChatMessage makeMsg(ai::ChatRole role, std::vector<ai::ContentPart> parts) {
  ai::ChatMessage m;
  m.role = role;
  m.parts = std::move(parts);
  return m;
}

ai::ContentPart textPart(const std::string& text) {
  ai::ContentPart p;
  p.type = ai::ContentPartType::TEXT;
  p.text = text;
  return p;
}

ai::ContentPart imagePart() {
  const std::vector<int8_t> bytes = {'j', 'p', 'g'};
  return ai::ContentPartBuilder::from_image_bytes(bytes, "image/jpeg");
}

ai::ContentPart validWavPart() {
  const std::vector<int8_t> riff_wave = {
      'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E',
  };
  return ai::ContentPartBuilder::from_audio_bytes(riff_wave, "audio/wav");
}

ai::ContentPart invalidWavPart() {
  ai::ContentPart p;
  p.type = ai::ContentPartType::AUDIO;
  p.data = "Zm9v";
  p.mime_type = "audio/wav";
  return p;
}

}  // namespace

TEST_SUITE("LiteRtLmModalityStripping") {
  TEST_CASE("all modalities available — no changes") {
    std::vector<ai::ChatMessage> h = {
        makeMsg(ai::ChatRole::USER, {textPart("hello")})};
    auto r = litertlm::stripUnavailableModalities(h, /*vision_ok=*/true,
                                                  /*audio_ok=*/true);
    CHECK(!r.error.has_value());
    CHECK(r.meta.empty());
    REQUIRE(r.history.size() == 1);
    CHECK(r.history[0].parts.size() == 1);
    CHECK(r.history[0].parts[0].type == ai::ContentPartType::TEXT);
  }

  TEST_CASE("vision unavailable — image parts stripped, text kept") {
    std::vector<ai::ChatMessage> h = {
        makeMsg(ai::ChatRole::USER, {textPart("describe this"), imagePart()})};
    auto r = litertlm::stripUnavailableModalities(h, /*vision_ok=*/false,
                                                  /*audio_ok=*/true);
    CHECK(!r.error.has_value());
    REQUIRE(r.history.size() == 1);
    REQUIRE(r.history[0].parts.size() == 1);
    CHECK(r.history[0].parts[0].type == ai::ContentPartType::TEXT);
    CHECK(r.meta.at(ai::MetadataKeys::STRIPPED_VISION_TURNS) == "1");
    CHECK(r.meta.at(ai::MetadataKeys::MODALITIES_STRIPPED) ==
          ai::MetadataValues::MODALITY_VISION);
    CHECK(r.meta.count(ai::MetadataKeys::STRIPPED_AUDIO_TURNS) == 0);
  }

  TEST_CASE("audio unavailable — audio parts stripped, text kept") {
    std::vector<ai::ChatMessage> h = {
        makeMsg(ai::ChatRole::USER, {textPart("transcribe"), validWavPart()})};
    auto r = litertlm::stripUnavailableModalities(h, /*vision_ok=*/true,
                                                  /*audio_ok=*/false);
    CHECK(!r.error.has_value());
    REQUIRE(r.history.size() == 1);
    REQUIRE(r.history[0].parts.size() == 1);
    CHECK(r.history[0].parts[0].type == ai::ContentPartType::TEXT);
    CHECK(r.meta.at(ai::MetadataKeys::STRIPPED_AUDIO_TURNS) == "1");
    CHECK(r.meta.at(ai::MetadataKeys::MODALITIES_STRIPPED) ==
          ai::MetadataValues::MODALITY_AUDIO);
    CHECK(r.meta.count(ai::MetadataKeys::STRIPPED_VISION_TURNS) == 0);
  }

  TEST_CASE("audio_ok — valid WAV passes validation") {
    std::vector<ai::ChatMessage> h = {
        makeMsg(ai::ChatRole::USER, {textPart("listen"), validWavPart()})};
    auto r = litertlm::stripUnavailableModalities(h, /*vision_ok=*/true,
                                                  /*audio_ok=*/true);
    CHECK(!r.error.has_value());
    REQUIRE(r.history[0].parts.size() == 2);
    CHECK(r.history[0].parts[1].type == ai::ContentPartType::AUDIO);
  }

  TEST_CASE("audio_ok — invalid WAV returns error before strip") {
    std::vector<ai::ChatMessage> h = {
        makeMsg(ai::ChatRole::USER, {textPart("listen"), invalidWavPart()})};
    auto r = litertlm::stripUnavailableModalities(h, /*vision_ok=*/true,
                                                  /*audio_ok=*/true);
    REQUIRE(r.error.has_value());
    const auto it = r.error->metadata.find(ai::MetadataKeys::ERROR);
    REQUIRE(it != r.error->metadata.end());
    CHECK(it->second.find("WAV") != std::string::npos);
  }

  TEST_CASE("image-only turn — parts become empty after strip") {
    std::vector<ai::ChatMessage> h = {
        makeMsg(ai::ChatRole::USER, {imagePart()})};
    auto r = litertlm::stripUnavailableModalities(h, /*vision_ok=*/false,
                                                  /*audio_ok=*/true);
    CHECK(!r.error.has_value());
    REQUIRE(r.history.size() == 1);
    CHECK(r.history[0].parts.empty());
    CHECK(r.meta.at(ai::MetadataKeys::STRIPPED_VISION_TURNS) == "1");
  }

  TEST_CASE(
      "multiple turns — only turns containing images increment the counter") {
    std::vector<ai::ChatMessage> h = {
        makeMsg(ai::ChatRole::USER, {textPart("text only")}),
        makeMsg(ai::ChatRole::USER, {imagePart()}),
        makeMsg(ai::ChatRole::ASSISTANT, {textPart("ok")}),
        makeMsg(ai::ChatRole::USER, {textPart("more text"), imagePart()}),
    };
    auto r = litertlm::stripUnavailableModalities(h, /*vision_ok=*/false,
                                                  /*audio_ok=*/true);
    CHECK(!r.error.has_value());
    CHECK(r.meta.at(ai::MetadataKeys::STRIPPED_VISION_TURNS) == "2");
    CHECK(r.history[0].parts.size() == 1);
    CHECK(r.history[2].parts.size() == 1);
  }

  TEST_CASE("mixed modalities unavailable — both counters incremented") {
    std::vector<ai::ChatMessage> h = {
        makeMsg(ai::ChatRole::USER, {imagePart(), validWavPart()})};
    auto r = litertlm::stripUnavailableModalities(h, /*vision_ok=*/false,
                                                  /*audio_ok=*/false);
    CHECK(!r.error.has_value());
    CHECK(r.meta.at(ai::MetadataKeys::STRIPPED_VISION_TURNS) == "1");
    CHECK(r.meta.at(ai::MetadataKeys::STRIPPED_AUDIO_TURNS) == "1");
    CHECK(r.meta.at(ai::MetadataKeys::MODALITIES_STRIPPED) ==
          ai::MetadataValues::MODALITY_VISION + "," +
              ai::MetadataValues::MODALITY_AUDIO);
    CHECK(r.history[0].parts.empty());
  }
}

#endif
