#include <doctest/doctest.h>
#include <memory>
#include <vector>
#include <thread>
#include <atomic>
#include "ai/runtime/orchestration/RuntimeModelPool.h"
#include "ai/runtime/interfaces/BackendInterfaces.h"
#include "ai/runtime/orchestration/BackendCapabilities.h"

namespace runtime = ::cortexkernel::ai::runtime;

namespace {

class MockBackendModel : public runtime::IBackendModel {
 public:
  explicit MockBackendModel(std::string path) : path_(std::move(path)) {}
  std::string modelId() const override { return path_; }
  size_t memoryUsageBytes() const override { return 1024; }
 private:
  std::string path_;
};

class CountingBackendAdapter : public runtime::IBackendAdapter {
 public:
  CountingBackendAdapter() = default;

  std::string backendId() const override { return "counting_mock"; }
  const runtime::BackendCapabilities& capabilities() const override { return caps_; }
  
  std::shared_ptr<runtime::IBackendModel> loadModel(
      const std::string& modelPath, const runtime::RuntimeRequest& /*request*/) override {
    
    // Simulate slow load to encourage race conditions
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    load_count_++;
    return std::make_shared<MockBackendModel>(modelPath);
  }
  
  std::shared_ptr<runtime::IBackendSession> createSession(
      std::shared_ptr<runtime::IBackendModel> /*model*/) override {
    return nullptr; // Not needed for this test
  }

  std::atomic<int> load_count_{0};

 private:
  runtime::BackendCapabilities caps_;
};

} // namespace

TEST_SUITE("ai::runtime::RuntimeModelPoolConcurrency") {
  TEST_CASE("Concurrent acquires of the same model deduplicate to a single load") {
    runtime::RuntimeModelPool pool;
    auto adapter = std::make_shared<CountingBackendAdapter>();
    runtime::RuntimeRequest req;
    
    const int num_threads = 10;
    std::vector<std::thread> threads;
    std::vector<absl::StatusOr<runtime::RuntimeModelLease>> results;
    for (int i = 0; i < num_threads; ++i) {
      results.push_back(absl::UnknownError("init"));
    }
    
    for (int i = 0; i < num_threads; ++i) {
      threads.emplace_back([&pool, adapter, &req, &results, i]() {
        results[i] = pool.acquireModel("concurrent_model", *adapter, req);
      });
    }
    
    for (auto& t : threads) {
      t.join();
    }
    
    // Verify all threads got a successful lease
    for (const auto& res : results) {
      REQUIRE(res.ok());
      CHECK(res.value().shared() != nullptr);
    }
    
    // Crucially, verify that the adapter was only called ONCE
    CHECK(adapter->load_count_.load() == 1);
  }
}
