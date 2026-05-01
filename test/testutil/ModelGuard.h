#ifndef CORTEXKERNEL_TEST_TESTUTIL_MODELGUARD_H_
#define CORTEXKERNEL_TEST_TESTUTIL_MODELGUARD_H_

#include <doctest/doctest.h>

#include <cstdlib>

inline const char* getLiteRtModelPath() { return std::getenv("LITERT_MODEL_PATH"); }
inline const char* getLiteRtModelBPath() { return std::getenv("LITERT_MODEL_B_PATH"); }
inline const char* getLiteRtImagePath() { return std::getenv("LITERT_IMAGE_PATH"); }
inline const char* getLiteRtAudioPath() { return std::getenv("LITERT_AUDIO_PATH"); }

// Place at the top of a TEST_CASE body to skip when the required env var is absent.
// Emits a doctest MESSAGE and returns from the test case.

// NOLINTBEGIN(cppcoreguidelines-macro-usage)
#define SKIP_IF_NO_MODEL()                                           \
  do {                                                               \
    if (!std::getenv("LITERT_MODEL_PATH")) {                         \
      MESSAGE("LITERT_MODEL_PATH unset — skipping");                 \
      return;                                                         \
    }                                                                 \
  } while (false)

#define SKIP_IF_NO_MODEL_B()                                         \
  do {                                                               \
    if (!std::getenv("LITERT_MODEL_B_PATH")) {                       \
      MESSAGE("LITERT_MODEL_B_PATH unset — skipping");               \
      return;                                                         \
    }                                                                 \
  } while (false)

#define SKIP_IF_NO_IMAGE()                                           \
  do {                                                               \
    if (!std::getenv("LITERT_IMAGE_PATH")) {                         \
      MESSAGE("LITERT_IMAGE_PATH unset — skipping");                 \
      return;                                                         \
    }                                                                 \
  } while (false)

#define SKIP_IF_NO_AUDIO()                                           \
  do {                                                               \
    if (!std::getenv("LITERT_AUDIO_PATH")) {                         \
      MESSAGE("LITERT_AUDIO_PATH unset — skipping");                 \
      return;                                                         \
    }                                                                 \
  } while (false)
// NOLINTEND(cppcoreguidelines-macro-usage)

#endif  // CORTEXKERNEL_TEST_TESTUTIL_MODELGUARD_H_
