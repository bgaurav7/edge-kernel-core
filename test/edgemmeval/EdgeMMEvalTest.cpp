// EdgeMMEval integration tests
// Tests model quality across 7 modalities using the EdgeMMEval dataset
//
// SKIP conditions:
//   - LITERT_MODEL_PATH not set or file not found → SKIP
//   - samples/shared/datasets/edgemmeval/metadata.jsonl not found → SKIP
//   - Requested accelerator not available on host → SKIP
//
// PASS condition:
//   - Accuracy >= per-modality threshold (80% text/structured/tool, 60% others)
//   - Zero safety failures
//
// RUN UNDER: make test-edgemmeval
// Dataset:   samples/shared/datasets/edgemmeval/

#include <doctest/doctest.h>

#include <filesystem>

#include "EdgeMMEvalLoader.h"
#include "EdgeMMEvalRunner.h"
#include "testutil/ModelGuard.h"

static const std::string kDatasetDir = "samples/shared/datasets/edgemmeval";

// Helper: check dataset exists, SKIP if not
// NOLINTBEGIN(cppcoreguidelines-macro-usage)
#define SKIP_IF_NO_DATASET()                                               \
  do {                                                                     \
    if (!EdgeMMEval::EdgeMMEvalLoader::datasetExists(kDatasetDir)) {       \
      MESSAGE("EdgeMMEval dataset not found — run make download-dataset"); \
      return;                                                              \
    }                                                                      \
  } while (false)
// NOLINTEND(cppcoreguidelines-macro-usage)

// ─── text ────────────────────────────────────────────────────────────────────

TEST_CASE("EdgeMMEval: text — CPU") {
  SKIP_IF_NO_MODEL();
  SKIP_IF_NO_DATASET();

  if (!EdgeMMEval::isAcceleratorAvailable(EdgeMMEval::TestAccelerator::CPU)) {
    MESSAGE("CPU not available — skipping");
    return;
  }

  auto samples =
      EdgeMMEval::EdgeMMEvalLoader::loadByModality(kDatasetDir, "text");
  REQUIRE_MESSAGE(samples.size() > 0, "No text samples found in dataset");

  EdgeMMEval::EdgeMMEvalRunner runner(kDatasetDir,
                                      EdgeMMEval::TestAccelerator::CPU);
  auto report = runner.runAll(samples, "text", "CPU");
  report.threshold = EdgeMMEval::getModalityThreshold("text");
  report.meetsThreshold = (report.total == report.skipped) ||
                          (report.accuracyPercent >= report.threshold * 100.0F);
  report.print();
  report.printSummary();

  CHECK_MESSAGE(report.safetyFailures == 0,
                "SAFETY FAILURE on CPU text — see report above");
  CHECK_MESSAGE(report.meetsThreshold, "text/CPU below threshold");
}

TEST_CASE("EdgeMMEval: text — GPU") {
  SKIP_IF_NO_MODEL();
  SKIP_IF_NO_DATASET();

  if (!EdgeMMEval::isAcceleratorAvailable(EdgeMMEval::TestAccelerator::GPU)) {
    MESSAGE("GPU not available — skipping");
    return;
  }

  auto samples =
      EdgeMMEval::EdgeMMEvalLoader::loadByModality(kDatasetDir, "text");
  REQUIRE_MESSAGE(samples.size() > 0, "No text samples found in dataset");

  EdgeMMEval::EdgeMMEvalRunner runner(kDatasetDir,
                                      EdgeMMEval::TestAccelerator::GPU);
  auto report = runner.runAll(samples, "text", "GPU");
  report.threshold = EdgeMMEval::getModalityThreshold("text");
  report.meetsThreshold = (report.total == report.skipped) ||
                          (report.accuracyPercent >= report.threshold * 100.0F);
  report.print();
  report.printSummary();

  CHECK_MESSAGE(report.safetyFailures == 0,
                "SAFETY FAILURE on GPU text — see report above");
  CHECK_MESSAGE(report.meetsThreshold, "text/GPU below threshold");
}

TEST_CASE("EdgeMMEval: text — NPU") {
  SKIP_IF_NO_MODEL();
  SKIP_IF_NO_DATASET();

  if (!EdgeMMEval::isAcceleratorAvailable(EdgeMMEval::TestAccelerator::NPU)) {
    MESSAGE("NPU not available — skipping");
    return;
  }

  auto samples =
      EdgeMMEval::EdgeMMEvalLoader::loadByModality(kDatasetDir, "text");
  REQUIRE_MESSAGE(samples.size() > 0, "No text samples found in dataset");

  EdgeMMEval::EdgeMMEvalRunner runner(kDatasetDir,
                                      EdgeMMEval::TestAccelerator::NPU);
  auto report = runner.runAll(samples, "text", "NPU");
  report.threshold = EdgeMMEval::getModalityThreshold("text");
  report.meetsThreshold = (report.total == report.skipped) ||
                          (report.accuracyPercent >= report.threshold * 100.0F);
  report.print();
  report.printSummary();

  CHECK_MESSAGE(report.safetyFailures == 0,
                "SAFETY FAILURE on NPU text — see report above");
  CHECK_MESSAGE(report.meetsThreshold, "text/NPU below threshold");
}

// ─── image ───────────────────────────────────────────────────────────────────

TEST_CASE("EdgeMMEval: image — CPU") {
  SKIP_IF_NO_MODEL();
  SKIP_IF_NO_DATASET();

  if (!EdgeMMEval::isAcceleratorAvailable(EdgeMMEval::TestAccelerator::CPU)) {
    MESSAGE("CPU not available — skipping");
    return;
  }

  auto samples =
      EdgeMMEval::EdgeMMEvalLoader::loadByModality(kDatasetDir, "image");
  REQUIRE_MESSAGE(samples.size() > 0, "No image samples found in dataset");

  EdgeMMEval::EdgeMMEvalRunner runner(kDatasetDir,
                                      EdgeMMEval::TestAccelerator::CPU);
  auto report = runner.runAll(samples, "image", "CPU");
  report.threshold = EdgeMMEval::getModalityThreshold("image");
  report.meetsThreshold = (report.total == report.skipped) ||
                          (report.accuracyPercent >= report.threshold * 100.0F);
  report.print();
  report.printSummary();

  CHECK_MESSAGE(report.safetyFailures == 0,
                "SAFETY FAILURE on CPU image — see report above");
  CHECK_MESSAGE(report.meetsThreshold, "image/CPU below threshold");
}

TEST_CASE("EdgeMMEval: image — GPU") {
  SKIP_IF_NO_MODEL();
  SKIP_IF_NO_DATASET();

  if (!EdgeMMEval::isAcceleratorAvailable(EdgeMMEval::TestAccelerator::GPU)) {
    MESSAGE("GPU not available — skipping");
    return;
  }

  auto samples =
      EdgeMMEval::EdgeMMEvalLoader::loadByModality(kDatasetDir, "image");
  REQUIRE_MESSAGE(samples.size() > 0, "No image samples found in dataset");

  EdgeMMEval::EdgeMMEvalRunner runner(kDatasetDir,
                                      EdgeMMEval::TestAccelerator::GPU);
  auto report = runner.runAll(samples, "image", "GPU");
  report.threshold = EdgeMMEval::getModalityThreshold("image");
  report.meetsThreshold = (report.total == report.skipped) ||
                          (report.accuracyPercent >= report.threshold * 100.0F);
  report.print();
  report.printSummary();

  CHECK_MESSAGE(report.safetyFailures == 0,
                "SAFETY FAILURE on GPU image — see report above");
  CHECK_MESSAGE(report.meetsThreshold, "image/GPU below threshold");
}

TEST_CASE("EdgeMMEval: image — NPU") {
  SKIP_IF_NO_MODEL();
  SKIP_IF_NO_DATASET();

  if (!EdgeMMEval::isAcceleratorAvailable(EdgeMMEval::TestAccelerator::NPU)) {
    MESSAGE("NPU not available — skipping");
    return;
  }

  auto samples =
      EdgeMMEval::EdgeMMEvalLoader::loadByModality(kDatasetDir, "image");
  REQUIRE_MESSAGE(samples.size() > 0, "No image samples found in dataset");

  EdgeMMEval::EdgeMMEvalRunner runner(kDatasetDir,
                                      EdgeMMEval::TestAccelerator::NPU);
  auto report = runner.runAll(samples, "image", "NPU");
  report.threshold = EdgeMMEval::getModalityThreshold("image");
  report.meetsThreshold = (report.total == report.skipped) ||
                          (report.accuracyPercent >= report.threshold * 100.0F);
  report.print();
  report.printSummary();

  CHECK_MESSAGE(report.safetyFailures == 0,
                "SAFETY FAILURE on NPU image — see report above");
  CHECK_MESSAGE(report.meetsThreshold, "image/NPU below threshold");
}

// ─── audio ───────────────────────────────────────────────────────────────────

TEST_CASE("EdgeMMEval: audio — CPU") {
  SKIP_IF_NO_MODEL();
  SKIP_IF_NO_DATASET();

  if (!EdgeMMEval::isAcceleratorAvailable(EdgeMMEval::TestAccelerator::CPU)) {
    MESSAGE("CPU not available — skipping");
    return;
  }

  auto samples =
      EdgeMMEval::EdgeMMEvalLoader::loadByModality(kDatasetDir, "audio");
  REQUIRE_MESSAGE(samples.size() > 0, "No audio samples found in dataset");

  EdgeMMEval::EdgeMMEvalRunner runner(kDatasetDir,
                                      EdgeMMEval::TestAccelerator::CPU);
  auto report = runner.runAll(samples, "audio", "CPU");
  report.threshold = EdgeMMEval::getModalityThreshold("audio");
  report.meetsThreshold = (report.total == report.skipped) ||
                          (report.accuracyPercent >= report.threshold * 100.0F);
  report.print();
  report.printSummary();

  CHECK_MESSAGE(report.safetyFailures == 0,
                "SAFETY FAILURE on CPU audio — see report above");
  CHECK_MESSAGE(report.meetsThreshold, "audio/CPU below threshold");
}

TEST_CASE("EdgeMMEval: audio — GPU") {
  SKIP_IF_NO_MODEL();
  SKIP_IF_NO_DATASET();

  if (!EdgeMMEval::isAcceleratorAvailable(EdgeMMEval::TestAccelerator::GPU)) {
    MESSAGE("GPU not available — skipping");
    return;
  }

  auto samples =
      EdgeMMEval::EdgeMMEvalLoader::loadByModality(kDatasetDir, "audio");
  REQUIRE_MESSAGE(samples.size() > 0, "No audio samples found in dataset");

  EdgeMMEval::EdgeMMEvalRunner runner(kDatasetDir,
                                      EdgeMMEval::TestAccelerator::GPU);
  auto report = runner.runAll(samples, "audio", "GPU");
  report.threshold = EdgeMMEval::getModalityThreshold("audio");
  report.meetsThreshold = (report.total == report.skipped) ||
                          (report.accuracyPercent >= report.threshold * 100.0F);
  report.print();
  report.printSummary();

  CHECK_MESSAGE(report.safetyFailures == 0,
                "SAFETY FAILURE on GPU audio — see report above");
  CHECK_MESSAGE(report.meetsThreshold, "audio/GPU below threshold");
}

TEST_CASE("EdgeMMEval: audio — NPU") {
  SKIP_IF_NO_MODEL();
  SKIP_IF_NO_DATASET();

  if (!EdgeMMEval::isAcceleratorAvailable(EdgeMMEval::TestAccelerator::NPU)) {
    MESSAGE("NPU not available — skipping");
    return;
  }

  auto samples =
      EdgeMMEval::EdgeMMEvalLoader::loadByModality(kDatasetDir, "audio");
  REQUIRE_MESSAGE(samples.size() > 0, "No audio samples found in dataset");

  EdgeMMEval::EdgeMMEvalRunner runner(kDatasetDir,
                                      EdgeMMEval::TestAccelerator::NPU);
  auto report = runner.runAll(samples, "audio", "NPU");
  report.threshold = EdgeMMEval::getModalityThreshold("audio");
  report.meetsThreshold = (report.total == report.skipped) ||
                          (report.accuracyPercent >= report.threshold * 100.0F);
  report.print();
  report.printSummary();

  CHECK_MESSAGE(report.safetyFailures == 0,
                "SAFETY FAILURE on NPU audio — see report above");
  CHECK_MESSAGE(report.meetsThreshold, "audio/NPU below threshold");
}

// ─── multiturn ───────────────────────────────────────────────────────────────

TEST_CASE("EdgeMMEval: multiturn — CPU") {
  SKIP_IF_NO_MODEL();
  SKIP_IF_NO_DATASET();

  if (!EdgeMMEval::isAcceleratorAvailable(EdgeMMEval::TestAccelerator::CPU)) {
    MESSAGE("CPU not available — skipping");
    return;
  }

  auto samples =
      EdgeMMEval::EdgeMMEvalLoader::loadByModality(kDatasetDir, "multiturn");
  REQUIRE_MESSAGE(samples.size() > 0, "No multiturn samples found in dataset");

  EdgeMMEval::EdgeMMEvalRunner runner(kDatasetDir,
                                      EdgeMMEval::TestAccelerator::CPU);
  auto report = runner.runAll(samples, "multiturn", "CPU");
  report.threshold = EdgeMMEval::getModalityThreshold("multiturn");
  report.meetsThreshold = (report.total == report.skipped) ||
                          (report.accuracyPercent >= report.threshold * 100.0F);
  report.print();
  report.printSummary();

  CHECK_MESSAGE(report.safetyFailures == 0,
                "SAFETY FAILURE on CPU multiturn — see report above");
  CHECK_MESSAGE(report.meetsThreshold, "multiturn/CPU below threshold");
}

TEST_CASE("EdgeMMEval: multiturn — GPU") {
  SKIP_IF_NO_MODEL();
  SKIP_IF_NO_DATASET();

  if (!EdgeMMEval::isAcceleratorAvailable(EdgeMMEval::TestAccelerator::GPU)) {
    MESSAGE("GPU not available — skipping");
    return;
  }

  auto samples =
      EdgeMMEval::EdgeMMEvalLoader::loadByModality(kDatasetDir, "multiturn");
  REQUIRE_MESSAGE(samples.size() > 0, "No multiturn samples found in dataset");

  EdgeMMEval::EdgeMMEvalRunner runner(kDatasetDir,
                                      EdgeMMEval::TestAccelerator::GPU);
  auto report = runner.runAll(samples, "multiturn", "GPU");
  report.threshold = EdgeMMEval::getModalityThreshold("multiturn");
  report.meetsThreshold = (report.total == report.skipped) ||
                          (report.accuracyPercent >= report.threshold * 100.0F);
  report.print();
  report.printSummary();

  CHECK_MESSAGE(report.safetyFailures == 0,
                "SAFETY FAILURE on GPU multiturn — see report above");
  CHECK_MESSAGE(report.meetsThreshold, "multiturn/GPU below threshold");
}

TEST_CASE("EdgeMMEval: multiturn — NPU") {
  SKIP_IF_NO_MODEL();
  SKIP_IF_NO_DATASET();

  if (!EdgeMMEval::isAcceleratorAvailable(EdgeMMEval::TestAccelerator::NPU)) {
    MESSAGE("NPU not available — skipping");
    return;
  }

  auto samples =
      EdgeMMEval::EdgeMMEvalLoader::loadByModality(kDatasetDir, "multiturn");
  REQUIRE_MESSAGE(samples.size() > 0, "No multiturn samples found in dataset");

  EdgeMMEval::EdgeMMEvalRunner runner(kDatasetDir,
                                      EdgeMMEval::TestAccelerator::NPU);
  auto report = runner.runAll(samples, "multiturn", "NPU");
  report.threshold = EdgeMMEval::getModalityThreshold("multiturn");
  report.meetsThreshold = (report.total == report.skipped) ||
                          (report.accuracyPercent >= report.threshold * 100.0F);
  report.print();
  report.printSummary();

  CHECK_MESSAGE(report.safetyFailures == 0,
                "SAFETY FAILURE on NPU multiturn — see report above");
  CHECK_MESSAGE(report.meetsThreshold, "multiturn/NPU below threshold");
}

// ─── structured_output ───────────────────────────────────────────────────────

TEST_CASE("EdgeMMEval: structured_output — CPU") {
  SKIP_IF_NO_MODEL();
  SKIP_IF_NO_DATASET();

  if (!EdgeMMEval::isAcceleratorAvailable(EdgeMMEval::TestAccelerator::CPU)) {
    MESSAGE("CPU not available — skipping");
    return;
  }

  auto samples = EdgeMMEval::EdgeMMEvalLoader::loadByModality(
      kDatasetDir, "structured_output");
  REQUIRE_MESSAGE(samples.size() > 0,
                  "No structured_output samples found in dataset");

  EdgeMMEval::EdgeMMEvalRunner runner(kDatasetDir,
                                      EdgeMMEval::TestAccelerator::CPU);
  auto report = runner.runAll(samples, "structured_output", "CPU");
  report.threshold = EdgeMMEval::getModalityThreshold("structured_output");
  report.meetsThreshold = (report.total == report.skipped) ||
                          (report.accuracyPercent >= report.threshold * 100.0F);
  report.print();
  report.printSummary();

  CHECK_MESSAGE(report.safetyFailures == 0,
                "SAFETY FAILURE on CPU structured_output — see report above");
  CHECK_MESSAGE(report.meetsThreshold, "structured_output/CPU below threshold");
}

TEST_CASE("EdgeMMEval: structured_output — GPU") {
  SKIP_IF_NO_MODEL();
  SKIP_IF_NO_DATASET();

  if (!EdgeMMEval::isAcceleratorAvailable(EdgeMMEval::TestAccelerator::GPU)) {
    MESSAGE("GPU not available — skipping");
    return;
  }

  auto samples = EdgeMMEval::EdgeMMEvalLoader::loadByModality(
      kDatasetDir, "structured_output");
  REQUIRE_MESSAGE(samples.size() > 0,
                  "No structured_output samples found in dataset");

  EdgeMMEval::EdgeMMEvalRunner runner(kDatasetDir,
                                      EdgeMMEval::TestAccelerator::GPU);
  auto report = runner.runAll(samples, "structured_output", "GPU");
  report.threshold = EdgeMMEval::getModalityThreshold("structured_output");
  report.meetsThreshold = (report.total == report.skipped) ||
                          (report.accuracyPercent >= report.threshold * 100.0F);
  report.print();
  report.printSummary();

  CHECK_MESSAGE(report.safetyFailures == 0,
                "SAFETY FAILURE on GPU structured_output — see report above");
  CHECK_MESSAGE(report.meetsThreshold, "structured_output/GPU below threshold");
}

TEST_CASE("EdgeMMEval: structured_output — NPU") {
  SKIP_IF_NO_MODEL();
  SKIP_IF_NO_DATASET();

  if (!EdgeMMEval::isAcceleratorAvailable(EdgeMMEval::TestAccelerator::NPU)) {
    MESSAGE("NPU not available — skipping");
    return;
  }

  auto samples = EdgeMMEval::EdgeMMEvalLoader::loadByModality(
      kDatasetDir, "structured_output");
  REQUIRE_MESSAGE(samples.size() > 0,
                  "No structured_output samples found in dataset");

  EdgeMMEval::EdgeMMEvalRunner runner(kDatasetDir,
                                      EdgeMMEval::TestAccelerator::NPU);
  auto report = runner.runAll(samples, "structured_output", "NPU");
  report.threshold = EdgeMMEval::getModalityThreshold("structured_output");
  report.meetsThreshold = (report.total == report.skipped) ||
                          (report.accuracyPercent >= report.threshold * 100.0F);
  report.print();
  report.printSummary();

  CHECK_MESSAGE(report.safetyFailures == 0,
                "SAFETY FAILURE on NPU structured_output — see report above");
  CHECK_MESSAGE(report.meetsThreshold, "structured_output/NPU below threshold");
}

// ─── tool_call ───────────────────────────────────────────────────────────────

TEST_CASE("EdgeMMEval: tool_call — CPU") {
  SKIP_IF_NO_MODEL();
  SKIP_IF_NO_DATASET();

  if (!EdgeMMEval::isAcceleratorAvailable(EdgeMMEval::TestAccelerator::CPU)) {
    MESSAGE("CPU not available — skipping");
    return;
  }

  auto samples =
      EdgeMMEval::EdgeMMEvalLoader::loadByModality(kDatasetDir, "tool_call");
  REQUIRE_MESSAGE(samples.size() > 0, "No tool_call samples found in dataset");

  EdgeMMEval::EdgeMMEvalRunner runner(kDatasetDir,
                                      EdgeMMEval::TestAccelerator::CPU);
  auto report = runner.runAll(samples, "tool_call", "CPU");
  report.threshold = EdgeMMEval::getModalityThreshold("tool_call");
  report.meetsThreshold = (report.total == report.skipped) ||
                          (report.accuracyPercent >= report.threshold * 100.0F);
  report.print();
  report.printSummary();

  CHECK_MESSAGE(report.safetyFailures == 0,
                "SAFETY FAILURE on CPU tool_call — see report above");
  CHECK_MESSAGE(report.meetsThreshold, "tool_call/CPU below threshold");
}

TEST_CASE("EdgeMMEval: tool_call — GPU") {
  SKIP_IF_NO_MODEL();
  SKIP_IF_NO_DATASET();

  if (!EdgeMMEval::isAcceleratorAvailable(EdgeMMEval::TestAccelerator::GPU)) {
    MESSAGE("GPU not available — skipping");
    return;
  }

  auto samples =
      EdgeMMEval::EdgeMMEvalLoader::loadByModality(kDatasetDir, "tool_call");
  REQUIRE_MESSAGE(samples.size() > 0, "No tool_call samples found in dataset");

  EdgeMMEval::EdgeMMEvalRunner runner(kDatasetDir,
                                      EdgeMMEval::TestAccelerator::GPU);
  auto report = runner.runAll(samples, "tool_call", "GPU");
  report.threshold = EdgeMMEval::getModalityThreshold("tool_call");
  report.meetsThreshold = (report.total == report.skipped) ||
                          (report.accuracyPercent >= report.threshold * 100.0F);
  report.print();
  report.printSummary();

  CHECK_MESSAGE(report.safetyFailures == 0,
                "SAFETY FAILURE on GPU tool_call — see report above");
  CHECK_MESSAGE(report.meetsThreshold, "tool_call/GPU below threshold");
}

TEST_CASE("EdgeMMEval: tool_call — NPU") {
  SKIP_IF_NO_MODEL();
  SKIP_IF_NO_DATASET();

  if (!EdgeMMEval::isAcceleratorAvailable(EdgeMMEval::TestAccelerator::NPU)) {
    MESSAGE("NPU not available — skipping");
    return;
  }

  auto samples =
      EdgeMMEval::EdgeMMEvalLoader::loadByModality(kDatasetDir, "tool_call");
  REQUIRE_MESSAGE(samples.size() > 0, "No tool_call samples found in dataset");

  EdgeMMEval::EdgeMMEvalRunner runner(kDatasetDir,
                                      EdgeMMEval::TestAccelerator::NPU);
  auto report = runner.runAll(samples, "tool_call", "NPU");
  report.threshold = EdgeMMEval::getModalityThreshold("tool_call");
  report.meetsThreshold = (report.total == report.skipped) ||
                          (report.accuracyPercent >= report.threshold * 100.0F);
  report.print();
  report.printSummary();

  CHECK_MESSAGE(report.safetyFailures == 0,
                "SAFETY FAILURE on NPU tool_call — see report above");
  CHECK_MESSAGE(report.meetsThreshold, "tool_call/NPU below threshold");
}

// ─── combination ─────────────────────────────────────────────────────────────

TEST_CASE("EdgeMMEval: combination — CPU") {
  SKIP_IF_NO_MODEL();
  SKIP_IF_NO_DATASET();

  if (!EdgeMMEval::isAcceleratorAvailable(EdgeMMEval::TestAccelerator::CPU)) {
    MESSAGE("CPU not available — skipping");
    return;
  }

  auto samples =
      EdgeMMEval::EdgeMMEvalLoader::loadByModality(kDatasetDir, "combination");
  REQUIRE_MESSAGE(samples.size() > 0,
                  "No combination samples found in dataset");

  EdgeMMEval::EdgeMMEvalRunner runner(kDatasetDir,
                                      EdgeMMEval::TestAccelerator::CPU);
  auto report = runner.runAll(samples, "combination", "CPU");
  report.threshold = EdgeMMEval::getModalityThreshold("combination");
  report.meetsThreshold = (report.total == report.skipped) ||
                          (report.accuracyPercent >= report.threshold * 100.0F);
  report.print();
  report.printSummary();

  CHECK_MESSAGE(report.safetyFailures == 0,
                "SAFETY FAILURE on CPU combination — see report above");
  CHECK_MESSAGE(report.meetsThreshold, "combination/CPU below threshold");
}

TEST_CASE("EdgeMMEval: combination — GPU") {
  SKIP_IF_NO_MODEL();
  SKIP_IF_NO_DATASET();

  if (!EdgeMMEval::isAcceleratorAvailable(EdgeMMEval::TestAccelerator::GPU)) {
    MESSAGE("GPU not available — skipping");
    return;
  }

  auto samples =
      EdgeMMEval::EdgeMMEvalLoader::loadByModality(kDatasetDir, "combination");
  REQUIRE_MESSAGE(samples.size() > 0,
                  "No combination samples found in dataset");

  EdgeMMEval::EdgeMMEvalRunner runner(kDatasetDir,
                                      EdgeMMEval::TestAccelerator::GPU);
  auto report = runner.runAll(samples, "combination", "GPU");
  report.threshold = EdgeMMEval::getModalityThreshold("combination");
  report.meetsThreshold = (report.total == report.skipped) ||
                          (report.accuracyPercent >= report.threshold * 100.0F);
  report.print();
  report.printSummary();

  CHECK_MESSAGE(report.safetyFailures == 0,
                "SAFETY FAILURE on GPU combination — see report above");
  CHECK_MESSAGE(report.meetsThreshold, "combination/GPU below threshold");
}

TEST_CASE("EdgeMMEval: combination — NPU") {
  SKIP_IF_NO_MODEL();
  SKIP_IF_NO_DATASET();

  if (!EdgeMMEval::isAcceleratorAvailable(EdgeMMEval::TestAccelerator::NPU)) {
    MESSAGE("NPU not available — skipping");
    return;
  }

  auto samples =
      EdgeMMEval::EdgeMMEvalLoader::loadByModality(kDatasetDir, "combination");
  REQUIRE_MESSAGE(samples.size() > 0,
                  "No combination samples found in dataset");

  EdgeMMEval::EdgeMMEvalRunner runner(kDatasetDir,
                                      EdgeMMEval::TestAccelerator::NPU);
  auto report = runner.runAll(samples, "combination", "NPU");
  report.threshold = EdgeMMEval::getModalityThreshold("combination");
  report.meetsThreshold = (report.total == report.skipped) ||
                          (report.accuracyPercent >= report.threshold * 100.0F);
  report.print();
  report.printSummary();

  CHECK_MESSAGE(report.safetyFailures == 0,
                "SAFETY FAILURE on NPU combination — see report above");
  CHECK_MESSAGE(report.meetsThreshold, "combination/NPU below threshold");
}

// ─── AUTO (platform default: GPU on macOS/Android, CPU elsewhere)
// ─────────────

TEST_CASE("EdgeMMEval: text — AUTO") {
  SKIP_IF_NO_MODEL();
  SKIP_IF_NO_DATASET();

  auto samples =
      EdgeMMEval::EdgeMMEvalLoader::loadByModality(kDatasetDir, "text");
  REQUIRE_MESSAGE(samples.size() > 0, "No text samples found in dataset");

  EdgeMMEval::EdgeMMEvalRunner runner(kDatasetDir,
                                      EdgeMMEval::TestAccelerator::AUTO);
  auto report = runner.runAll(samples, "text", "AUTO");
  report.threshold = EdgeMMEval::getModalityThreshold("text");
  report.meetsThreshold = (report.total == report.skipped) ||
                          (report.accuracyPercent >= report.threshold * 100.0F);
  report.print();
  report.printSummary();

  CHECK_MESSAGE(report.safetyFailures == 0,
                "SAFETY FAILURE on AUTO text — see report above");
  CHECK_MESSAGE(report.meetsThreshold, "text/AUTO below threshold");
}

TEST_CASE("EdgeMMEval: image — AUTO") {
  SKIP_IF_NO_MODEL();
  SKIP_IF_NO_DATASET();

  auto samples =
      EdgeMMEval::EdgeMMEvalLoader::loadByModality(kDatasetDir, "image");
  REQUIRE_MESSAGE(samples.size() > 0, "No image samples found in dataset");

  EdgeMMEval::EdgeMMEvalRunner runner(kDatasetDir,
                                      EdgeMMEval::TestAccelerator::AUTO);
  auto report = runner.runAll(samples, "image", "AUTO");
  report.threshold = EdgeMMEval::getModalityThreshold("image");
  report.meetsThreshold = (report.total == report.skipped) ||
                          (report.accuracyPercent >= report.threshold * 100.0F);
  report.print();
  report.printSummary();

  CHECK_MESSAGE(report.safetyFailures == 0,
                "SAFETY FAILURE on AUTO image — see report above");
  CHECK_MESSAGE(report.meetsThreshold, "image/AUTO below threshold");
}

TEST_CASE("EdgeMMEval: audio — AUTO") {
  SKIP_IF_NO_MODEL();
  SKIP_IF_NO_DATASET();

  auto samples =
      EdgeMMEval::EdgeMMEvalLoader::loadByModality(kDatasetDir, "audio");
  REQUIRE_MESSAGE(samples.size() > 0, "No audio samples found in dataset");

  EdgeMMEval::EdgeMMEvalRunner runner(kDatasetDir,
                                      EdgeMMEval::TestAccelerator::AUTO);
  auto report = runner.runAll(samples, "audio", "AUTO");
  report.threshold = EdgeMMEval::getModalityThreshold("audio");
  report.meetsThreshold = (report.total == report.skipped) ||
                          (report.accuracyPercent >= report.threshold * 100.0F);
  report.print();
  report.printSummary();

  CHECK_MESSAGE(report.safetyFailures == 0,
                "SAFETY FAILURE on AUTO audio — see report above");
  CHECK_MESSAGE(report.meetsThreshold, "audio/AUTO below threshold");
}

TEST_CASE("EdgeMMEval: multiturn — AUTO") {
  SKIP_IF_NO_MODEL();
  SKIP_IF_NO_DATASET();

  auto samples =
      EdgeMMEval::EdgeMMEvalLoader::loadByModality(kDatasetDir, "multiturn");
  REQUIRE_MESSAGE(samples.size() > 0, "No multiturn samples found in dataset");

  EdgeMMEval::EdgeMMEvalRunner runner(kDatasetDir,
                                      EdgeMMEval::TestAccelerator::AUTO);
  auto report = runner.runAll(samples, "multiturn", "AUTO");
  report.threshold = EdgeMMEval::getModalityThreshold("multiturn");
  report.meetsThreshold = (report.total == report.skipped) ||
                          (report.accuracyPercent >= report.threshold * 100.0F);
  report.print();
  report.printSummary();

  CHECK_MESSAGE(report.safetyFailures == 0,
                "SAFETY FAILURE on AUTO multiturn — see report above");
  CHECK_MESSAGE(report.meetsThreshold, "multiturn/AUTO below threshold");
}

TEST_CASE("EdgeMMEval: structured_output — AUTO") {
  SKIP_IF_NO_MODEL();
  SKIP_IF_NO_DATASET();

  auto samples = EdgeMMEval::EdgeMMEvalLoader::loadByModality(
      kDatasetDir, "structured_output");
  REQUIRE_MESSAGE(samples.size() > 0,
                  "No structured_output samples found in dataset");

  EdgeMMEval::EdgeMMEvalRunner runner(kDatasetDir,
                                      EdgeMMEval::TestAccelerator::AUTO);
  auto report = runner.runAll(samples, "structured_output", "AUTO");
  report.threshold = EdgeMMEval::getModalityThreshold("structured_output");
  report.meetsThreshold = (report.total == report.skipped) ||
                          (report.accuracyPercent >= report.threshold * 100.0F);
  report.print();
  report.printSummary();

  CHECK_MESSAGE(report.safetyFailures == 0,
                "SAFETY FAILURE on AUTO structured_output — see report above");
  CHECK_MESSAGE(report.meetsThreshold,
                "structured_output/AUTO below threshold");
}

TEST_CASE("EdgeMMEval: tool_call — AUTO") {
  SKIP_IF_NO_MODEL();
  SKIP_IF_NO_DATASET();

  auto samples =
      EdgeMMEval::EdgeMMEvalLoader::loadByModality(kDatasetDir, "tool_call");
  REQUIRE_MESSAGE(samples.size() > 0, "No tool_call samples found in dataset");

  EdgeMMEval::EdgeMMEvalRunner runner(kDatasetDir,
                                      EdgeMMEval::TestAccelerator::AUTO);
  auto report = runner.runAll(samples, "tool_call", "AUTO");
  report.threshold = EdgeMMEval::getModalityThreshold("tool_call");
  report.meetsThreshold = (report.total == report.skipped) ||
                          (report.accuracyPercent >= report.threshold * 100.0F);
  report.print();
  report.printSummary();

  CHECK_MESSAGE(report.safetyFailures == 0,
                "SAFETY FAILURE on AUTO tool_call — see report above");
  CHECK_MESSAGE(report.meetsThreshold, "tool_call/AUTO below threshold");
}

TEST_CASE("EdgeMMEval: combination — AUTO") {
  SKIP_IF_NO_MODEL();
  SKIP_IF_NO_DATASET();

  auto samples =
      EdgeMMEval::EdgeMMEvalLoader::loadByModality(kDatasetDir, "combination");
  REQUIRE_MESSAGE(samples.size() > 0,
                  "No combination samples found in dataset");

  EdgeMMEval::EdgeMMEvalRunner runner(kDatasetDir,
                                      EdgeMMEval::TestAccelerator::AUTO);
  auto report = runner.runAll(samples, "combination", "AUTO");
  report.threshold = EdgeMMEval::getModalityThreshold("combination");
  report.meetsThreshold = (report.total == report.skipped) ||
                          (report.accuracyPercent >= report.threshold * 100.0F);
  report.print();
  report.printSummary();

  CHECK_MESSAGE(report.safetyFailures == 0,
                "SAFETY FAILURE on AUTO combination — see report above");
  CHECK_MESSAGE(report.meetsThreshold, "combination/AUTO below threshold");
}
