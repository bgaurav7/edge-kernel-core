#ifndef LITEKERNEL_TEST_TESTUTIL_MODELGUARD_H_
#define LITEKERNEL_TEST_TESTUTIL_MODELGUARD_H_

#include <doctest/doctest.h>

#include <cstdlib>
#include <filesystem>

#ifdef LITEKERNEL_WITH_LITERTLM
#include "testutil/RuntimeTestBootstrap.h"
#endif

inline const char* getLiteRtModelPath() {
  return std::getenv("LITERT_MODEL_PATH");
}
inline const char* getLiteRtModelBPath() {
  return std::getenv("LITERT_MODEL_B_PATH");
}
inline const char* getLiteRtImagePath() {
  return std::getenv("LITERT_IMAGE_PATH");
}
inline const char* getLiteRtAudioPath() {
  return std::getenv("LITERT_AUDIO_PATH");
}
inline const char* getLlamaModelPath() {
  return std::getenv("LLAMA_MODEL_PATH");
}
inline const char* getEdgeMMEvalDatasetDir() {
  return std::getenv("EDGEMMEVAL_DATASET_DIR");
}

// Place at the top of a TEST_CASE body to skip when the required env var is
// absent or the path does not exist on disk.

// NOLINTBEGIN(cppcoreguidelines-macro-usage)
#define SKIP_IF_NO_MODEL()                                             \
  do {                                                                 \
    const char* _litekernel_model_path = std::getenv("LITERT_MODEL_PATH");     \
    if (!_litekernel_model_path || !std::filesystem::exists(_litekernel_model_path)) { \
      MESSAGE("LITERT_MODEL_PATH unset or file absent — skipping");    \
      return;                                                          \
    }                                                                  \
    TestUtil::ensureRuntimeBootstrapped();                             \
  } while (false)

#define SKIP_IF_NO_MODEL_B()                                           \
  do {                                                                 \
    const char* _litekernel_model_path = std::getenv("LITERT_MODEL_B_PATH");   \
    if (!_litekernel_model_path || !std::filesystem::exists(_litekernel_model_path)) { \
      MESSAGE("LITERT_MODEL_B_PATH unset or file absent — skipping");  \
      return;                                                          \
    }                                                                  \
  } while (false)

#define SKIP_IF_NO_IMAGE()                                          \
  do {                                                              \
    const char* _litekernel_img_path = std::getenv("LITERT_IMAGE_PATH");    \
    if (!_litekernel_img_path || !std::filesystem::exists(_litekernel_img_path)) {  \
      MESSAGE("LITERT_IMAGE_PATH unset or file absent — skipping"); \
      return;                                                       \
    }                                                               \
  } while (false)

#define SKIP_IF_NO_AUDIO()                                             \
  do {                                                                 \
    const char* _litekernel_audio_path = std::getenv("LITERT_AUDIO_PATH");     \
    if (!_litekernel_audio_path || !std::filesystem::exists(_litekernel_audio_path)) { \
      MESSAGE("LITERT_AUDIO_PATH unset or file absent — skipping");    \
      return;                                                          \
    }                                                                  \
  } while (false)

#define SKIP_IF_NO_LLAMA_MODEL()                                       \
  do {                                                                 \
    const char* _litekernel_llama_path = std::getenv("LLAMA_MODEL_PATH");      \
    if (!_litekernel_llama_path || !std::filesystem::exists(_litekernel_llama_path)) { \
      MESSAGE("LLAMA_MODEL_PATH unset or file absent — skipping");     \
      return;                                                          \
    }                                                                  \
  } while (false)

// Skips when EDGEMMEVAL_DATASET_DIR is unset or the directory does not exist.
// Set to the root of the EdgeMMEval dataset (contains images/ and audio/
// subdirs).
#define SKIP_IF_NO_EDGEMMEVAL_DATASET()                                      \
  do {                                                                       \
    const char* _litekernel_ds = std::getenv("EDGEMMEVAL_DATASET_DIR");              \
    if (!_litekernel_ds || !std::filesystem::is_directory(_litekernel_ds)) {                 \
      MESSAGE("EDGEMMEVAL_DATASET_DIR unset or not a directory — skipping"); \
      return;                                                                \
    }                                                                        \
  } while (false)
// NOLINTEND(cppcoreguidelines-macro-usage)

#endif  // LITEKERNEL_TEST_TESTUTIL_MODELGUARD_H_
