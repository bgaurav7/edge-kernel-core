#include <doctest/doctest.h>
#include <memory>
#include "ai/runtime/host/RuntimeHost.h"
#include "ai/runtime/orchestration/ModelOrchestrator.h"
#include "ai/runtime/orchestration/BackendCapabilityRegistry.h"
#include "ai/runtime/orchestration/RuntimeModelPool.h"
#include "ai/llamacpp/LlamaCppBackendAdapter.h"
#include <cortexkernel/core/ai/ToolDefinition.h>
#include <cortexkernel/core/ai/StreamingCallback.h>
#include <cortexkernel/core/ai/StreamingChunk.h>
#include <cortexkernel/core/ai/ChatMessage.h>
#include <cortexkernel/core/ai/ChatRole.h>
#include <cortexkernel/core/ai/ContentPart.h>
#include <cortexkernel/core/ai/ContentPartType.h>
#include <cortexkernel/core/ai/ConstrainedDecoding.h>
#include <cortexkernel/core/ai/ConstraintType.h>

#ifdef CK_WITH_LITERTLM
#include "ai/litertlm/LiteRtLmBackendAdapter.h"
#endif

namespace runtime = ::cortexkernel::ai::runtime;
namespace llamacpp = ::cortexkernel::ai::llamacpp;
namespace ai_core = ::cortexkernel::core::ai;

#ifdef CK_WITH_LITERTLM
namespace litertlm = ::cortexkernel::litertlm;
#endif

// ---------------------------------------------------------------------------
// Configurable test doubles for capability-routing tests
// ---------------------------------------------------------------------------

namespace {

// A backend session that carries the ID of the adapter that created it,
// allowing tests to verify which adapter the orchestrator selected.
class ConfigurableTestSession : public runtime::IBackendSession {
 public:
  explicit ConfigurableTestSession(std::string backend_id)
      : backend_id_(std::move(backend_id)) {}

  const std::string& backend_id() const { return backend_id_; }

  runtime::RuntimeResponse execute(const runtime::RuntimeRequest& req) override {
    runtime::RuntimeResponse res;
    res.sessionId = req.sessionId;
    return res;
  }
  std::shared_ptr<runtime::IInferenceJob> executeStreaming(
      const runtime::RuntimeRequest&) override {
    return nullptr;
  }
  void reset() override {}
  void cancel() override {}
  absl::StatusOr<std::vector<float>> executeEmbedding(
      const runtime::RuntimeRequest&) override {
    return std::vector<float>{};
  }

 private:
  std::string backend_id_;
};

class ConfigurableTestModel : public runtime::IBackendModel {
 public:
  explicit ConfigurableTestModel(std::string path) : path_(std::move(path)) {}
  std::string modelId() const override { return path_; }
  size_t memoryUsageBytes() const override { return 0; }
 private:
  std::string path_;
};

// An adapter whose capabilities are fully controlled at construction time.
// Supported extensions are set via capabilities.supported_extensions.
class ConfigurableTestAdapter : public runtime::IBackendAdapter {
 public:
  ConfigurableTestAdapter(std::string id, runtime::BackendCapabilities caps)
      : id_(std::move(id)), caps_(std::move(caps)) {}

  std::string backendId() const override { return id_; }
  const runtime::BackendCapabilities& capabilities() const override { return caps_; }

  std::shared_ptr<runtime::IBackendModel> loadModel(
      const std::string& path, const runtime::RuntimeRequest&) override {
    return std::make_shared<ConfigurableTestModel>(path);
  }
  std::shared_ptr<runtime::IBackendSession> createSession(
      std::shared_ptr<runtime::IBackendModel>) override {
    return std::make_shared<ConfigurableTestSession>(id_);
  }

 private:
  std::string id_;
  runtime::BackendCapabilities caps_;
};

// Null streaming listener — presence of a non-null listener is what triggers
// the streaming capability check in calculateMatchScore().
class NullStreamingCallback : public ai_core::StreamingCallback {
 public:
  void on_chunk(const ai_core::StreamingChunk&) override {}
  void on_complete(const std::optional<ai_core::TokenUsage>&) override {}
  void on_error(const std::string&) override {}
};

// Helper: returns the backend_id() of the session returned by createSession(),
// or "" if the result is not ok or the session is the wrong type.
std::string selectedBackend(
    absl::StatusOr<std::shared_ptr<runtime::IBackendSession>> result) {
  if (!result.ok()) return "";
  auto* ts = dynamic_cast<ConfigurableTestSession*>(result.value().get());
  return ts ? ts->backend_id() : "";
}

}  // namespace

TEST_SUITE("ai::runtime::ModelOrchestrator") {
  TEST_CASE("Orchestrator routes by extension") {
    runtime::RuntimeHost::instance().resetForTest();
    auto& orchestrator = runtime::RuntimeHost::instance().orchestrator();
    
    auto llama_adapter = std::make_shared<llamacpp::LlamaCppBackendAdapter>();
    orchestrator.registry().registerAdapter(llama_adapter);

#ifdef CK_WITH_LITERTLM
    auto litert_adapter = std::make_shared<litertlm::LiteRtLmBackendAdapter>();
    orchestrator.registry().registerAdapter(litert_adapter);
#endif

    runtime::RuntimeRequest req;
    
    // 1. GGUF extension should route to llamacpp
    auto session_llama = orchestrator.createSession("test_model.gguf", req);
    REQUIRE(session_llama.ok());
    CHECK(session_llama.value() != nullptr);

#ifdef CK_WITH_LITERTLM
    // 2. TFLITE extension routes to litertlm (session creation needs a real model).
    auto candidates = orchestrator.registry().findAdaptersForExtension(".tflite");
    REQUIRE(candidates.size() >= 1);
    CHECK(candidates[0]->backendId() == "litertlm");
#endif
  }

  TEST_CASE("Registry finds adapters for extension") {
    runtime::BackendCapabilityRegistry registry;
    auto llama_adapter = std::make_shared<llamacpp::LlamaCppBackendAdapter>();
    registry.registerAdapter(llama_adapter);

    auto candidates = registry.findAdaptersForExtension(".gguf");
    REQUIRE(candidates.size() == 1);
    CHECK(candidates[0]->backendId() == "llamacpp");

    auto empty = registry.findAdaptersForExtension(".unknown");
    CHECK(empty.empty());
  }

  TEST_CASE("ModelPool caches loaded models") {
    runtime::RuntimeModelPool pool;
    auto adapter = std::make_shared<llamacpp::LlamaCppBackendAdapter>();
    runtime::RuntimeRequest req;
    
    auto lease1 = pool.acquireModel("model_a", *adapter, req);
    REQUIRE(lease1.ok());
    auto shared_model = lease1.value().shared();
    
    // Acquire same model again
    auto lease2 = pool.acquireModel("model_a", *adapter, req);
    REQUIRE(lease2.ok());
    CHECK(lease2.value().shared() == shared_model);
  }

  TEST_CASE("Orchestrator routes by capability (embeddings)") {
    runtime::RuntimeHost::instance().resetForTest();
    auto& orchestrator = runtime::RuntimeHost::instance().orchestrator();
    
    // Llama stub supports embeddings, LiteRT doesn't.
    auto llama_adapter = std::make_shared<llamacpp::LlamaCppBackendAdapter>();
    orchestrator.registry().registerAdapter(llama_adapter);

#ifdef CK_WITH_LITERTLM
    auto litert_adapter = std::make_shared<::cortexkernel::litertlm::LiteRtLmBackendAdapter>();
    orchestrator.registry().registerAdapter(litert_adapter);
#endif

    runtime::RuntimeRequest req;
    req.metadata["task_type"] = "embedding";
    
    // Without an extension, it searches all adapters.
    // LiteRT doesn't support embeddings, so it skips it.
    auto session = orchestrator.createSession("model_path_without_extension", req);
    
    // Fallback finds Llama which DOES support it.
    REQUIRE(session.ok());
  }

  TEST_CASE("Orchestrator fails safely on capability mismatch with no fallback") {
    runtime::RuntimeHost::instance().resetForTest();
    auto& orchestrator = runtime::RuntimeHost::instance().orchestrator();
    
    // Register ONLY LiteRT
#ifdef CK_WITH_LITERTLM
    auto litert_adapter = std::make_shared<::cortexkernel::litertlm::LiteRtLmBackendAdapter>();
    orchestrator.registry().registerAdapter(litert_adapter);
#endif

    runtime::RuntimeRequest req;
    req.metadata["task_type"] = "embedding";
    
    auto session = orchestrator.createSession("model.tflite", req);
    
#ifdef CK_WITH_LITERTLM
    // Should hard-fail since the only registered adapter doesn't support embeddings.
    REQUIRE_FALSE(session.ok());
    CHECK(session.status().code() == absl::StatusCode::kNotFound);
#endif
  }
}

// ---------------------------------------------------------------------------
// Routing tests: tools / streaming / thinking
// ---------------------------------------------------------------------------
// These tests use ConfigurableTestAdapter (defined above) to pin capabilities
// and verify that calculateMatchScore correctly selects (or rejects) adapters
// for each capability dimension.  No real models or backends are loaded.
// ---------------------------------------------------------------------------

TEST_SUITE("ai::runtime::ModelOrchestrator — capability routing") {

  // Helper: builds a fresh orchestrator owning a clean registry and pool.
  auto make_orchestrator = []() {
    return runtime::ModelOrchestrator(
        std::make_unique<runtime::BackendCapabilityRegistry>(),
        std::make_unique<runtime::RuntimeModelPool>());
  };

  TEST_CASE("tools request routes to tools-capable adapter") {
    auto orch = make_orchestrator();

    runtime::BackendCapabilities no_tools;
    no_tools.supports_tools = false;

    runtime::BackendCapabilities with_tools;
    with_tools.supports_tools = true;

    orch.registry().registerAdapter(
        std::make_shared<ConfigurableTestAdapter>("basic", no_tools));
    orch.registry().registerAdapter(
        std::make_shared<ConfigurableTestAdapter>("tools_backend", with_tools));

    runtime::RuntimeRequest req;
    req.settings.tools.push_back(ai_core::ToolDefinition{"search", "Web search", {}});

    CHECK(selectedBackend(orch.createSession("model", req)) == "tools_backend");
  }

  TEST_CASE("tools request fails hard when no adapter supports tools") {
    auto orch = make_orchestrator();

    runtime::BackendCapabilities no_tools;
    no_tools.supports_tools = false;

    orch.registry().registerAdapter(
        std::make_shared<ConfigurableTestAdapter>("basic", no_tools));

    runtime::RuntimeRequest req;
    req.settings.tools.push_back(ai_core::ToolDefinition{"search", "Web search", {}});

    auto result = orch.createSession("model", req);
    REQUIRE_FALSE(result.ok());
    CHECK(result.status().code() == absl::StatusCode::kNotFound);
  }

  TEST_CASE("streaming request routes to streaming-capable adapter") {
    auto orch = make_orchestrator();

    runtime::BackendCapabilities no_stream;
    no_stream.supports_streaming = false;

    runtime::BackendCapabilities with_stream;
    with_stream.supports_streaming = true;

    orch.registry().registerAdapter(
        std::make_shared<ConfigurableTestAdapter>("batch_only", no_stream));
    orch.registry().registerAdapter(
        std::make_shared<ConfigurableTestAdapter>("stream_backend", with_stream));

    runtime::RuntimeRequest req;
    req.listener = std::make_shared<NullStreamingCallback>();

    CHECK(selectedBackend(orch.createSession("model", req)) == "stream_backend");
  }

  TEST_CASE("streaming request fails hard when no adapter supports streaming") {
    auto orch = make_orchestrator();

    runtime::BackendCapabilities no_stream;
    no_stream.supports_streaming = false;

    orch.registry().registerAdapter(
        std::make_shared<ConfigurableTestAdapter>("batch_only", no_stream));

    runtime::RuntimeRequest req;
    req.listener = std::make_shared<NullStreamingCallback>();

    auto result = orch.createSession("model", req);
    REQUIRE_FALSE(result.ok());
    CHECK(result.status().code() == absl::StatusCode::kNotFound);
  }

  TEST_CASE("thinking request routes to thinking-capable adapter") {
    auto orch = make_orchestrator();

    runtime::BackendCapabilities no_think;
    no_think.supports_thinking = false;

    runtime::BackendCapabilities with_think;
    with_think.supports_thinking = true;

    orch.registry().registerAdapter(
        std::make_shared<ConfigurableTestAdapter>("standard", no_think));
    orch.registry().registerAdapter(
        std::make_shared<ConfigurableTestAdapter>("thinking_backend", with_think));

    runtime::RuntimeRequest req;
    req.settings.enable_thinking = true;

    CHECK(selectedBackend(orch.createSession("model", req)) == "thinking_backend");
  }

  TEST_CASE("thinking request fails hard when no adapter supports thinking") {
    auto orch = make_orchestrator();

    runtime::BackendCapabilities no_think;
    no_think.supports_thinking = false;

    orch.registry().registerAdapter(
        std::make_shared<ConfigurableTestAdapter>("standard", no_think));

    runtime::RuntimeRequest req;
    req.settings.enable_thinking = true;

    auto result = orch.createSession("model", req);
    REQUIRE_FALSE(result.ok());
    CHECK(result.status().code() == absl::StatusCode::kNotFound);
  }

  // ── Vision ────────────────────────────────────────────────────────────────

  TEST_CASE("vision request routes to vision-capable adapter") {
    auto orch = make_orchestrator();

    runtime::BackendCapabilities no_vision;
    no_vision.supports_vision = false;

    runtime::BackendCapabilities with_vision;
    with_vision.supports_vision = true;

    orch.registry().registerAdapter(
        std::make_shared<ConfigurableTestAdapter>("text_only", no_vision));
    orch.registry().registerAdapter(
        std::make_shared<ConfigurableTestAdapter>("vision_backend", with_vision));

    runtime::RuntimeRequest req;
    ai_core::ChatMessage msg;
    msg.role = ai_core::ChatRole::USER;
    msg.parts = {ai_core::ContentPart{ai_core::ContentPartType::IMAGE}};
    req.history = {msg};

    CHECK(selectedBackend(orch.createSession("model", req)) == "vision_backend");
  }

  TEST_CASE("vision request fails hard when no adapter supports vision") {
    auto orch = make_orchestrator();

    runtime::BackendCapabilities no_vision;
    no_vision.supports_vision = false;

    orch.registry().registerAdapter(
        std::make_shared<ConfigurableTestAdapter>("text_only", no_vision));

    runtime::RuntimeRequest req;
    ai_core::ChatMessage msg;
    msg.role = ai_core::ChatRole::USER;
    msg.parts = {ai_core::ContentPart{ai_core::ContentPartType::IMAGE}};
    req.history = {msg};

    auto result = orch.createSession("model", req);
    REQUIRE_FALSE(result.ok());
    CHECK(result.status().code() == absl::StatusCode::kNotFound);
  }

  // ── Audio ─────────────────────────────────────────────────────────────────

  TEST_CASE("audio request routes to audio-capable adapter") {
    auto orch = make_orchestrator();

    runtime::BackendCapabilities no_audio;
    no_audio.supports_audio = false;

    runtime::BackendCapabilities with_audio;
    with_audio.supports_audio = true;

    orch.registry().registerAdapter(
        std::make_shared<ConfigurableTestAdapter>("no_audio", no_audio));
    orch.registry().registerAdapter(
        std::make_shared<ConfigurableTestAdapter>("audio_backend", with_audio));

    runtime::RuntimeRequest req;
    ai_core::ChatMessage msg;
    msg.role = ai_core::ChatRole::USER;
    msg.parts = {ai_core::ContentPart{ai_core::ContentPartType::AUDIO}};
    req.history = {msg};

    CHECK(selectedBackend(orch.createSession("model", req)) == "audio_backend");
  }

  TEST_CASE("audio request fails hard when no adapter supports audio") {
    auto orch = make_orchestrator();

    runtime::BackendCapabilities no_audio;
    no_audio.supports_audio = false;

    orch.registry().registerAdapter(
        std::make_shared<ConfigurableTestAdapter>("no_audio", no_audio));

    runtime::RuntimeRequest req;
    ai_core::ChatMessage msg;
    msg.role = ai_core::ChatRole::USER;
    msg.parts = {ai_core::ContentPart{ai_core::ContentPartType::AUDIO}};
    req.history = {msg};

    auto result = orch.createSession("model", req);
    REQUIRE_FALSE(result.ok());
    CHECK(result.status().code() == absl::StatusCode::kNotFound);
  }

  // ── Structured output ─────────────────────────────────────────────────────

  TEST_CASE("structured-output request routes to structured-output-capable adapter") {
    auto orch = make_orchestrator();

    runtime::BackendCapabilities no_structured;
    no_structured.supports_structured_output = false;

    runtime::BackendCapabilities with_structured;
    with_structured.supports_structured_output = true;

    orch.registry().registerAdapter(
        std::make_shared<ConfigurableTestAdapter>("plain", no_structured));
    orch.registry().registerAdapter(
        std::make_shared<ConfigurableTestAdapter>("structured_backend", with_structured));

    runtime::RuntimeRequest req;
    ai_core::ConstrainedDecoding cd;
    cd.type = ai_core::ConstraintType::JSON_SCHEMA;
    cd.constraint = R"({"type":"object"})";
    req.settings.constrained_decoding = cd;

    CHECK(selectedBackend(orch.createSession("model", req)) == "structured_backend");
  }

  TEST_CASE("structured-output request fails hard when no adapter supports it") {
    auto orch = make_orchestrator();

    runtime::BackendCapabilities no_structured;
    no_structured.supports_structured_output = false;

    orch.registry().registerAdapter(
        std::make_shared<ConfigurableTestAdapter>("plain", no_structured));

    runtime::RuntimeRequest req;
    ai_core::ConstrainedDecoding cd;
    cd.type = ai_core::ConstraintType::JSON_SCHEMA;
    cd.constraint = R"({"type":"object"})";
    req.settings.constrained_decoding = cd;

    auto result = orch.createSession("model", req);
    REQUIRE_FALSE(result.ok());
    CHECK(result.status().code() == absl::StatusCode::kNotFound);
  }
}
