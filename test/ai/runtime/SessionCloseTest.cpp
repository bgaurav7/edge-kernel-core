#include <doctest/doctest.h>
#include <edgekernel/core/runtime/EdgeKernelRuntime.h>
#include <edgekernel/core/runtime/InferenceRuntime.h>
#include <edgekernel/core/runtime/InferenceSession.h>
#include <edgekernel/core/runtime/SessionOptions.h>

#include <thread>
#include <vector>

#include "ai/runtime/host/RuntimeHost.h"
#include "ai/runtime/sessions/SessionCoordinator.h"

namespace runtime = ::edgekernel::ai::runtime;
namespace sdk_runtime = ::edgekernel::core::runtime;

TEST_SUITE("ai::runtime::SessionClose") {
  TEST_CASE("close from several threads releases the session exactly once") {
    constexpr int kRounds = 200;
    constexpr int kThreads = 8;
    runtime::RuntimeHost::instance().resetForTest();
    auto& sessions = runtime::RuntimeHost::instance().sessions();
    auto runtime_sdk = sdk_runtime::EdgeKernelRuntime::get_runtime();

    for (int round = 0; round < kRounds; ++round) {
      sdk_runtime::SessionOptions options;
      options.background_execution = true;
      auto session = runtime_sdk->create_session("model.tflite", options);
      REQUIRE(session != nullptr);

      std::vector<std::thread> threads;
      threads.reserve(kThreads);
      for (int t = 0; t < kThreads; ++t) {
        threads.emplace_back([&session] { session->close(); });
      }
      for (auto& thread : threads) thread.join();

      // The background count must be back to zero: a second release would
      // leave it at -1, so one increment and one decrement then ends below 0.
      sessions.incrementBackgroundCount();
      REQUIRE(sessions.decrementBackgroundCount() == 0);
    }
    CHECK(sessions.activeSessionCount() == 0);
  }

  TEST_CASE("close is idempotent and cancel after close is harmless") {
    runtime::RuntimeHost::instance().resetForTest();
    auto runtime_sdk = sdk_runtime::EdgeKernelRuntime::get_runtime();
    sdk_runtime::SessionOptions options;
    auto session = runtime_sdk->create_session("model.tflite", options);
    REQUIRE(session != nullptr);
    session->close();
    session->close();
    session->cancel();
    CHECK_FALSE(session->get_metadata().is_active);
  }
}
