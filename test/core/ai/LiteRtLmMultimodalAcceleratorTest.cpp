#include <doctest/doctest.h>

#ifdef CK_WITH_LITERTLM

#include "testutil/ModelGuard.h"

#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtLmAccelerator.h>
#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtLmChatCompletion.h>
#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtLmHistoryOverflowPolicy.h>
#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtLmSettings.h>
#include <com/cortexswarm/cortexkernel/core/ChatMessage.h>
#include <com/cortexswarm/cortexkernel/core/ChatRole.h>
#include <com/cortexswarm/cortexkernel/core/ContentPart.h>
#include <com/cortexswarm/cortexkernel/core/ContentPartType.h>
#include <com/cortexswarm/cortexkernel/core/ExecutionSettings.h>

#include <filesystem>
#include <string>
#include <vector>

// Multimodal accelerator tests — require:
//   LITERT_MODEL_PATH  — path to a vision+audio capable .litertlm model
//
// Fixture files are committed to the repo under
//   samples/shared/datasets/fixtures/
// (samples/shared/datasets/sample/) resolved at build time via
// CK_TEST_FIXTURES_DIR (cmake-injected). No additional env vars needed.
//
// Samples: images/sample_image.jpg ("What shape is in this image?")
//          audio/sample_audio.wav  ("Transcribe this audio clip.", 16 kHz, ~2.75 s)
//
// EDGEMMEVAL_DATASET_DIR overrides the fixture root when the full dataset is
// present (e.g. during EdgeMMEval benchmark runs).
//
// All four accelerators (AUTO, CPU, GPU, NPU) are tested for both modalities.
// When a modality is unavailable at runtime the engine strips it and sets
// metadata; the test detects stripping and skips rather than failing.
// NPU tests use allowFallback=true, exercising the NPU→GPU→CPU chain even on
// platforms where no NPU driver is present.

namespace {

namespace ck_core = com::cortexswarm::cortexkernel::core;
namespace ck_ai   = com::cortexswarm::cortexkernel::ai::litertlm;

// EdgeMMEval sample IDs used for this test suite.
static constexpr const char* kImageSample = "images/sample_image.jpg";
static constexpr const char* kAudioSample = "audio/sample_audio.wav";

// Returns the fixtures root: EDGEMMEVAL_DATASET_DIR if set (full dataset),
// otherwise the committed fixtures bundled with the repo.
std::string fixturesRoot() {
  const char* env = getEdgeMMEvalDatasetDir();
  if (env && std::filesystem::is_directory(env)) return env;
#ifdef CK_TEST_FIXTURES_DIR
  return CK_TEST_FIXTURES_DIR;
#else
  return {};
#endif
}

std::string datasetPath(const char* relativePath) {
  auto root = fixturesRoot();
  if (root.empty()) return {};  // caller checks for missing path
  return root + "/" + relativePath;
}

bool fixturesMissing() {
  return fixturesRoot().empty();
}

ck_ai::LiteRtLmSettings makeMultimodalSettings(ck_ai::LiteRtLmAccelerator accel,
                                                bool enableVision,
                                                bool enableAudio) {
  ck_ai::LiteRtLmSettings s;
  s.model_path              = std::string{getLiteRtModelPath()};
  s.accelerator             = accel;
  s.allow_fallback          = true;
  s.allow_modality_fallback = true;
  s.enable_vision           = enableVision;
  s.enable_audio            = enableAudio;
  s.vision_accelerator      = ck_ai::LiteRtLmAccelerator::GPU;
  s.audio_accelerator       = ck_ai::LiteRtLmAccelerator::CPU;
  s.history_overflow_policy = ck_ai::LiteRtLmHistoryOverflowPolicy::ROLLING_WINDOW;
  return s;
}

ck_core::ChatMessage makeImageQuery(const std::string& imagePath) {
  ck_core::ChatMessage msg;
  msg.role = ck_core::ChatRole::USER;

  ck_core::ContentPart textPart;
  textPart.type = ck_core::ContentPartType::TEXT;
  textPart.text = "What shape is in this image?";
  msg.parts.push_back(textPart);

  ck_core::ContentPart imgPart;
  imgPart.type      = ck_core::ContentPartType::IMAGE;
  imgPart.image_url = imagePath;
  msg.parts.push_back(imgPart);

  return msg;
}

ck_core::ChatMessage makeAudioQuery(const std::string& audioPath) {
  ck_core::ChatMessage msg;
  msg.role = ck_core::ChatRole::USER;

  ck_core::ContentPart textPart;
  textPart.type = ck_core::ContentPartType::TEXT;
  textPart.text = "Transcribe this audio clip.";
  msg.parts.push_back(textPart);

  ck_core::ContentPart audPart;
  audPart.type      = ck_core::ContentPartType::AUDIO;
  audPart.audio_url = audioPath;
  msg.parts.push_back(audPart);

  return msg;
}

bool visionStripped(const ck_core::InferenceResult& r) {
  return r.metadata.count("strippedVisionTurns") > 0;
}

bool audioStripped(const ck_core::InferenceResult& r) {
  return r.metadata.count("strippedAudioTurns") > 0;
}

}  // namespace

// ─── Vision × accelerator (IMG-001.jpg) ──────────────────────────────────────

TEST_SUITE("Multimodal — vision x accelerator [IMG-001]") {

  TEST_CASE("AUTO: image query succeeds or modality stripped") {
    SKIP_IF_NO_MODEL();
    if (fixturesMissing()) { MESSAGE("Fixtures dir missing — skip"); return; }

    auto c = ck_ai::LiteRtLmChatCompletion::make(
        "mm-vision-auto",
        makeMultimodalSettings(ck_ai::LiteRtLmAccelerator::AUTO, true, false));
    auto r = c->run_completion({makeImageQuery(datasetPath(kImageSample))},
                               ck_core::ExecutionSettings{});
    if (visionStripped(r)) { MESSAGE("Vision stripped (AUTO) — skip"); return; }
    CHECK(r.metadata.count("error") == 0);
    CHECK(!r.text.empty());
  }

  TEST_CASE("CPU: image query succeeds or modality stripped") {
    SKIP_IF_NO_MODEL();
    if (fixturesMissing()) { MESSAGE("Fixtures dir missing — skip"); return; }

    auto c = ck_ai::LiteRtLmChatCompletion::make(
        "mm-vision-cpu",
        makeMultimodalSettings(ck_ai::LiteRtLmAccelerator::CPU, true, false));
    auto r = c->run_completion({makeImageQuery(datasetPath(kImageSample))},
                               ck_core::ExecutionSettings{});
    if (visionStripped(r)) { MESSAGE("Vision stripped (CPU) — skip"); return; }
    CHECK(r.metadata.count("error") == 0);
    CHECK(!r.text.empty());
  }

  TEST_CASE("GPU: image query succeeds or modality stripped") {
    SKIP_IF_NO_MODEL();
    if (fixturesMissing()) { MESSAGE("Fixtures dir missing — skip"); return; }

    auto c = ck_ai::LiteRtLmChatCompletion::make(
        "mm-vision-gpu",
        makeMultimodalSettings(ck_ai::LiteRtLmAccelerator::GPU, true, false));
    auto r = c->run_completion({makeImageQuery(datasetPath(kImageSample))},
                               ck_core::ExecutionSettings{});
    if (visionStripped(r)) { MESSAGE("Vision stripped (GPU) — skip"); return; }
    CHECK(r.metadata.count("error") == 0);
    CHECK(!r.text.empty());
  }

  TEST_CASE("NPU: image query succeeds or falls back via NPU→GPU→CPU chain") {
    SKIP_IF_NO_MODEL();
    if (fixturesMissing()) { MESSAGE("Fixtures dir missing — skip"); return; }

    // NPU unavailable on most dev platforms; allowFallback routes NPU→GPU→CPU.
    auto c = ck_ai::LiteRtLmChatCompletion::make(
        "mm-vision-npu",
        makeMultimodalSettings(ck_ai::LiteRtLmAccelerator::NPU, true, false));
    auto r = c->run_completion({makeImageQuery(datasetPath(kImageSample))},
                               ck_core::ExecutionSettings{});
    if (visionStripped(r)) { MESSAGE("Vision stripped (NPU chain) — skip"); return; }
    CHECK(r.metadata.count("error") == 0);
    CHECK(!r.text.empty());
  }
}

// ─── Audio × accelerator (AUD-009.wav) ───────────────────────────────────────
// Audio executor is always CPU regardless of primary text accelerator.

TEST_SUITE("Multimodal — audio x accelerator [AUD-009]") {

  TEST_CASE("AUTO: audio query succeeds or modality stripped") {
    SKIP_IF_NO_MODEL();
    if (fixturesMissing()) { MESSAGE("Fixtures dir missing — skip"); return; }

    auto c = ck_ai::LiteRtLmChatCompletion::make(
        "mm-audio-auto",
        makeMultimodalSettings(ck_ai::LiteRtLmAccelerator::AUTO, false, true));
    auto r = c->run_completion({makeAudioQuery(datasetPath(kAudioSample))},
                               ck_core::ExecutionSettings{});
    if (audioStripped(r)) { MESSAGE("Audio stripped (AUTO) — skip"); return; }
    CHECK(r.metadata.count("error") == 0);
    CHECK(!r.text.empty());
  }

  TEST_CASE("CPU: audio query succeeds or modality stripped") {
    SKIP_IF_NO_MODEL();
    if (fixturesMissing()) { MESSAGE("Fixtures dir missing — skip"); return; }

    auto c = ck_ai::LiteRtLmChatCompletion::make(
        "mm-audio-cpu",
        makeMultimodalSettings(ck_ai::LiteRtLmAccelerator::CPU, false, true));
    auto r = c->run_completion({makeAudioQuery(datasetPath(kAudioSample))},
                               ck_core::ExecutionSettings{});
    if (audioStripped(r)) { MESSAGE("Audio stripped (CPU) — skip"); return; }
    CHECK(r.metadata.count("error") == 0);
    CHECK(!r.text.empty());
  }

  TEST_CASE("GPU: audio query succeeds or modality stripped") {
    SKIP_IF_NO_MODEL();
    if (fixturesMissing()) { MESSAGE("Fixtures dir missing — skip"); return; }

    // Text decoding on GPU; audio executor is always CPU regardless.
    auto c = ck_ai::LiteRtLmChatCompletion::make(
        "mm-audio-gpu",
        makeMultimodalSettings(ck_ai::LiteRtLmAccelerator::GPU, false, true));
    auto r = c->run_completion({makeAudioQuery(datasetPath(kAudioSample))},
                               ck_core::ExecutionSettings{});
    if (audioStripped(r)) { MESSAGE("Audio stripped (GPU text) — skip"); return; }
    CHECK(r.metadata.count("error") == 0);
    CHECK(!r.text.empty());
  }

  TEST_CASE("NPU: audio query succeeds or falls back via NPU→GPU→CPU chain") {
    SKIP_IF_NO_MODEL();
    if (fixturesMissing()) { MESSAGE("Fixtures dir missing — skip"); return; }

    auto c = ck_ai::LiteRtLmChatCompletion::make(
        "mm-audio-npu",
        makeMultimodalSettings(ck_ai::LiteRtLmAccelerator::NPU, false, true));
    auto r = c->run_completion({makeAudioQuery(datasetPath(kAudioSample))},
                               ck_core::ExecutionSettings{});
    if (audioStripped(r)) { MESSAGE("Audio stripped (NPU chain) — skip"); return; }
    CHECK(r.metadata.count("error") == 0);
    CHECK(!r.text.empty());
  }
}

#endif  // CK_WITH_LITERTLM
