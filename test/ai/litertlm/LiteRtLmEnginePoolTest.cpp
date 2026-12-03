// Engine pool lifetime: reuse, release, capacity, eviction and load failures.
// Engines are built without a vendor engine, so no model is needed.

#include <doctest/doctest.h>

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "LiteRtLmEngine.h"
#include "LiteRtLmEnginePool.h"
#include "ai/runtime/governance/MemoryBudgetManager.h"
#include "ai/runtime/governance/ResourceGovernor.h"
#include "ai/runtime/host/RuntimeHost.h"
#include "ai/runtime/interfaces/RuntimeRequestResponse.h"

namespace llm = ::edgekernel::litertlm;
namespace runtime = ::edgekernel::ai::runtime;

namespace {

std::shared_ptr<llm::LiteRtLmEngine> fakeEngine() {
  return std::make_shared<llm::LiteRtLmEngine>(
      llm::EngineConfig{}, nullptr, llm::ModelCapabilities{}, false, false,
      llm::EngineCreationTier::REQUESTED);
}

llm::LiteRtLmEnginePoolConfig capacity(int engines) {
  llm::LiteRtLmEnginePoolConfig config;
  config.max_loaded_engines = engines;
  return config;
}

struct CountingLoader {
  std::shared_ptr<std::atomic<int>> calls =
      std::make_shared<std::atomic<int>>(0);

  std::shared_ptr<llm::LiteRtLmEngine> operator()(
      const std::string&, const runtime::RuntimeRequest&) const {
    ++*calls;
    return fakeEngine();
  }
};

// LRU order uses steady_clock; keep successive uses distinguishable.
void tick() { std::this_thread::sleep_for(std::chrono::milliseconds(2)); }

}  // namespace

TEST_SUITE("LiteRtLmEnginePool lifetime") {
  TEST_CASE("the same model and config is loaded once and shared") {
    CountingLoader loader;
    llm::LiteRtLmEnginePool pool(loader, capacity(2));
    const runtime::RuntimeRequest req;

    auto first = pool.acquireEngine("a", req);
    auto second = pool.acquireEngine("a", req);

    CHECK(first == second);
    CHECK(loader.calls->load() == 1);
    CHECK(pool.loadedEngineCount() == 1);
  }

  TEST_CASE("an engine nobody holds is evicted to make room") {
    CountingLoader loader;
    llm::LiteRtLmEnginePool pool(loader, capacity(1));
    const runtime::RuntimeRequest req;
    std::weak_ptr<llm::LiteRtLmEngine> first = pool.acquireEngine("a", req);

    auto second = pool.acquireEngine("b", req);

    CHECK(second != nullptr);
    CHECK(first.expired());
    CHECK(pool.loadedEngineCount() == 1);
  }

  TEST_CASE("when every engine is in use a new model is refused, not loaded") {
    CountingLoader loader;
    llm::LiteRtLmEnginePool pool(loader, capacity(1));
    const runtime::RuntimeRequest req;
    auto held = pool.acquireEngine("a", req);

    auto refused = pool.acquireEngine("b", req);

    CHECK(refused == nullptr);
    CHECK(loader.calls->load() == 1);
    CHECK(pool.loadedEngineCount() == 1);
  }

  TEST_CASE("the old engine is destroyed before the new one loads") {
    std::weak_ptr<llm::LiteRtLmEngine> first;
    bool first_alive_during_second_load = true;
    llm::LiteRtLmEnginePool pool(
        [&](const std::string& path, const runtime::RuntimeRequest&) {
          if (path == "b") first_alive_during_second_load = !first.expired();
          return fakeEngine();
        },
        capacity(1));
    const runtime::RuntimeRequest req;
    first = pool.acquireEngine("a", req);

    pool.acquireEngine("b", req);

    CHECK_FALSE(first_alive_during_second_load);
  }

  TEST_CASE("the least recently used idle engine goes first") {
    CountingLoader loader;
    llm::LiteRtLmEnginePool pool(loader, capacity(2));
    const runtime::RuntimeRequest req;
    std::weak_ptr<llm::LiteRtLmEngine> a = pool.acquireEngine("a", req);
    tick();
    std::weak_ptr<llm::LiteRtLmEngine> b = pool.acquireEngine("b", req);
    tick();
    pool.acquireEngine("a", req);  // a is now newer than b
    tick();

    pool.acquireEngine("c", req);

    CHECK_FALSE(a.expired());
    CHECK(b.expired());
  }

  TEST_CASE("an engine in use survives while an idle one is evicted") {
    CountingLoader loader;
    llm::LiteRtLmEnginePool pool(loader, capacity(2));
    const runtime::RuntimeRequest req;
    auto held = pool.acquireEngine("a", req);
    tick();
    std::weak_ptr<llm::LiteRtLmEngine> idle = pool.acquireEngine("b", req);

    auto third = pool.acquireEngine("c", req);

    CHECK(third != nullptr);
    CHECK(idle.expired());
    CHECK(pool.acquireEngine("a", req) == held);
  }

  TEST_CASE("a loader that returns nothing can be retried") {
    int calls = 0;
    llm::LiteRtLmEnginePool pool(
        [&](const std::string&, const runtime::RuntimeRequest&) {
          return ++calls == 1 ? nullptr : fakeEngine();
        });
    const runtime::RuntimeRequest req;

    CHECK(pool.acquireEngine("a", req) == nullptr);
    CHECK(pool.acquireEngine("a", req) != nullptr);
  }

  TEST_CASE(
      "a loader that throws is reported as a failure and can be retried") {
    int calls = 0;
    llm::LiteRtLmEnginePool pool(
        [&](const std::string&, const runtime::RuntimeRequest&)
            -> std::shared_ptr<llm::LiteRtLmEngine> {
          if (++calls == 1) throw std::runtime_error("load failed");
          return fakeEngine();
        });
    const runtime::RuntimeRequest req;
    std::shared_ptr<llm::LiteRtLmEngine> failed;

    CHECK_NOTHROW(failed = pool.acquireEngine("a", req));
    CHECK(failed == nullptr);
    std::shared_ptr<llm::LiteRtLmEngine> retried;
    CHECK_NOTHROW(retried = pool.acquireEngine("a", req));
    CHECK(retried != nullptr);
  }

  TEST_CASE(
      "concurrent callers share one load, then the engine can be evicted") {
    std::atomic<int> calls{0};
    llm::LiteRtLmEnginePool pool(
        [&](const std::string&, const runtime::RuntimeRequest&) {
          ++calls;
          std::this_thread::sleep_for(std::chrono::milliseconds(30));
          return fakeEngine();
        },
        capacity(1));
    std::weak_ptr<llm::LiteRtLmEngine> shared;
    {
      std::vector<std::shared_ptr<llm::LiteRtLmEngine>> results(8);
      std::vector<std::thread> threads;
      for (int i = 0; i < 8; ++i) {
        threads.emplace_back([&, i] {
          results[i] = pool.acquireEngine("a", runtime::RuntimeRequest{});
        });
      }
      for (auto& t : threads) t.join();

      CHECK(calls.load() == 1);
      for (const auto& result : results) CHECK(result == results.front());
      shared = results.front();
    }

    auto next = pool.acquireEngine("b", runtime::RuntimeRequest{});

    CHECK(next != nullptr);
    CHECK(shared.expired());
  }

  TEST_CASE("eviction gives back the memory that loading reported") {
    const auto path =
        (std::filesystem::temp_directory_path() / "edgekernel_pool_test.bin")
            .string();
    std::ofstream(path) << std::string(4096, 'x');
    auto& memory = runtime::RuntimeHost::instance().governor().memory();
    const auto category = runtime::MemoryCategory::MODEL_WEIGHTS;
    const std::size_t before = memory.getUsage(category);
    CountingLoader loader;
    llm::LiteRtLmEnginePool pool(loader, capacity(1));
    runtime::RuntimeRequest req;
    req.backend_config_json = "{}";

    pool.acquireEngine(path, req);
    CHECK(memory.getUsage(category) == before + 4096);
    pool.acquireEngine("missing-model", req);

    CHECK(memory.getUsage(category) == before);
    std::remove(path.c_str());
  }
}
