#include <cortexkernel/core/ai/ErrorMessages.h>
#include <doctest/doctest.h>

namespace ai = ::cortexkernel::core::ai;

TEST_SUITE("ErrorMessages — stable codes") {
  TEST_CASE("constants match Lime-defined codes") {
    CHECK(ai::ErrorMessages::KV_CACHE_BUDGET_EXCEEDED ==
          "KV_CACHE_BUDGET_EXCEEDED");
    CHECK(ai::ErrorMessages::ALL_MESSAGE_CONTENT_STRIPPED ==
          "ALL_MESSAGE_CONTENT_STRIPPED");
    CHECK(ai::ErrorMessages::MODEL_FILE_CORRUPT_OR_INCOMPATIBLE ==
          "MODEL_FILE_CORRUPT_OR_INCOMPATIBLE");
  }
}
