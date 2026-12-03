#include <edgekernel/core/ai/AiSettings.h>
#include <edgekernel/core/ai/litertlm/LiteRtLm.h>
#include <edgekernel/core/ai/litertlm/LiteRtLmChatCompletion.h>
#include <edgekernel/core/ai/litertlm/LiteRtLmEmbedding.h>
#include <edgekernel/core/ai/litertlm/LiteRtLmTextGeneration.h>
#include <edgekernel/core/runtime/EdgeKernelRuntime.h>
#include <edgekernel/core/runtime/ExecutionPriority.h>
#include <edgekernel/core/runtime/InferenceRuntime.h>
#include <edgekernel/core/runtime/InferenceSession.h>
#include <edgekernel/core/runtime/SessionOptions.h>

#include <iostream>
#include <mutex>
#include <nlohmann/json.hpp>

#include "LiteRtLmBackendAdapter.h"
#include "LiteRtLmChatCompletion.h"
#include "LiteRtLmEmbedding.h"
#include "LiteRtLmEngineConfigJson.h"
#include "LiteRtLmTextGeneration.h"
#include "ai/runtime/host/RuntimeHost.h"
#include "ai/runtime/interfaces/RuntimeRequestResponse.h"
#include "ai/runtime/orchestration/IBackendRegistrationPolicy.h"
#include "ai/runtime/sessions/SessionCoordinator.h"

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

namespace edgekernel::litertlm {

namespace ai = ::edgekernel::core::ai;
namespace runtime = ::edgekernel::ai::runtime;

namespace {

// ---------------------------------------------------------------------------
// LiteRtLmRegistrationPolicy
// Pluggable strategy for registering LiteRtLmBackendAdapter with the runtime
// orchestrator. Applied during RuntimeHost::initialize() or immediately on
// setRegistrationPolicy() if the runtime is already initialized.
// ---------------------------------------------------------------------------
class LiteRtLmRegistrationPolicy : public runtime::IBackendRegistrationPolicy {
 public:
  void registerBackends(runtime::ModelOrchestrator& orchestrator) override {
    runtime::BackendCapabilities caps;
    caps.backendId = "litertlm";
    caps.supportsStreaming = true;
    caps.supportsVision = true;  // adapter handles fallback internally
    caps.supportsAudio = true;
    caps.supportsEmbeddings = true;
    caps.supportsStructuredOutput = true;
    caps.supportsTools = true;
    caps.supportsThinking = true;
    caps.supportedModelExtensions = {".litertlm", ".task", ".tflite"};
    orchestrator.registerAdapter(std::make_unique<LiteRtLmBackendAdapter>(),
                                 caps);
  }
};

// Ensures LiteRtLmBackendAdapter is registered and the runtime is initialized.
// Called at the start of every make_internal / Tier-1 factory path.
// Re-registers after RuntimeHost::resetForTest() (no static once_flag — that
// would skip registration after test resets clear the orchestrator).
void ensureBackendRegistered() {
  auto& host = runtime::RuntimeHost::instance();
  if (host.hasBackend()) return;
  static std::mutex mtx;
  std::lock_guard<std::mutex> lock(mtx);
  if (!host.hasBackend()) {
    host.setRegistrationPolicy(std::make_unique<LiteRtLmRegistrationPolicy>());
    host.initialize();
  }
}

// Metal prebuilt packaging on iOS has the wrong architecture, so probe always
// fails. Disable it by default on iOS; users can re-enable if needed.
bool resolveProbeMultimodal(bool requested) {
#if defined(__APPLE__) && defined(TARGET_OS_IOS) && TARGET_OS_IOS
  (void)requested;
  return false;
#else
  return requested;
#endif
}

::edgekernel::litertlm::EngineConfig toEngineConfig(
    const ai::AiSettings& settings) {
  return ::edgekernel::litertlm::EngineConfig{
      settings.model_path,
      settings.accelerator,
      settings.allow_fallback,
      settings.enable_vision,
      settings.enable_audio,
      settings.vision_accelerator,
      settings.audio_accelerator,
      static_cast<int>(settings.wait_timeout_seconds),
      settings.allow_modality_fallback,
      resolveProbeMultimodal(settings.probe_multimodal_on_init),
      {},  // probeImageBase64: use built-in default
      settings.history_overflow_policy,
      static_cast<int>(settings.max_history_tokens),
      settings.enable_speculative_decoding,
      settings.model_family};
}

// Selects an adapter via capability routing and attaches a backend session.
// Falls back to primaryAdapter() when routing finds no match but a backend
// is registered (single-backend deployments).
void attachBackendSession(const std::string& session_id,
                          const std::string& model_path,
                          const runtime::RoutingRequest& routing,
                          const std::string& config_json) {
  auto& host = runtime::RuntimeHost::instance();
  auto logical = host.sessions().getSession(session_id);
  if (!logical || logical->getBackendSession()) return;

  auto adapter = host.orchestrator().selectAdapter(routing);
  if (!adapter) adapter = host.orchestrator().primaryAdapter();
  if (!adapter) return;

  runtime::RuntimeRequest req;
  req.sessionId = session_id;
  req.backend_config_json = config_json;
  if (auto backend_session = adapter->createSession(model_path, req)) {
    logical->attachBackendSession(std::move(backend_session));
  }
}

}  // namespace

std::shared_ptr<::edgekernel::litertlm::LiteRtLmChatCompletion>
LiteRtLmChatCompletion::make_internal(
    const std::shared_ptr<::edgekernel::core::runtime::InferenceSession>&
        session,
    const ai::AiSettings& settings) {
  auto engine_cfg = toEngineConfig(settings);
  ensureBackendRegistered();
  runtime::RoutingRequest routing;
  routing.modelPath = settings.model_path;
  routing.requiresVision = settings.enable_vision;
  routing.requiresAudio = settings.enable_audio;
  attachBackendSession(session->get_id(), settings.model_path, routing,
                       serializeEngineConfig(engine_cfg));
  ::edgekernel::litertlm::LiteRtLmChatCompletion::Config config{
      session->get_id(), engine_cfg, nullptr};

  auto conn = std::shared_ptr<::edgekernel::litertlm::LiteRtLmChatCompletion>(
      new ::edgekernel::litertlm::LiteRtLmChatCompletion(config, session));
  if (!conn->has_backend()) {
    std::cerr << "[LiteRtLmChatCompletion] Session has no backend attached.\n";
    return nullptr;
  }
  return conn;
}

std::shared_ptr<::edgekernel::litertlm::LiteRtLmTextGeneration>
LiteRtLmTextGeneration::make_internal(
    const std::shared_ptr<::edgekernel::core::runtime::InferenceSession>&
        session,
    const ai::AiSettings& settings) {
  auto engine_cfg = toEngineConfig(settings);
  ensureBackendRegistered();
  runtime::RoutingRequest routing;
  routing.modelPath = settings.model_path;
  attachBackendSession(session->get_id(), settings.model_path, routing,
                       serializeEngineConfig(engine_cfg));
  ::edgekernel::litertlm::LiteRtLmTextGeneration::Config config{
      session->get_id(), engine_cfg, nullptr};

  auto conn = std::shared_ptr<::edgekernel::litertlm::LiteRtLmTextGeneration>(
      new ::edgekernel::litertlm::LiteRtLmTextGeneration(config, session));
  if (!conn->has_backend()) {
    std::cerr << "[LiteRtLmTextGeneration] Session has no backend attached.\n";
    return nullptr;
  }
  return conn;
}

std::shared_ptr<::edgekernel::litertlm::LiteRtLmEmbedding>
LiteRtLmEmbedding::make_internal(
    const std::shared_ptr<::edgekernel::core::runtime::InferenceSession>&
        session,
    const ai::AiSettings& settings) {
  EmbeddingSessionConfig esc{settings.model_path, 0, settings.accelerator,
                             settings.allow_fallback};
  ensureBackendRegistered();
  runtime::RoutingRequest routing;
  routing.modelPath = settings.model_path;
  routing.requiresEmbeddings = true;
  attachBackendSession(session->get_id(), settings.model_path, routing, "");
  ::edgekernel::litertlm::LiteRtLmEmbedding::Config config{
      session->get_id(), esc, settings.normalize_embeddings, nullptr};

  auto conn = std::shared_ptr<::edgekernel::litertlm::LiteRtLmEmbedding>(
      new ::edgekernel::litertlm::LiteRtLmEmbedding(config, session));
  if (!conn->is_backend_available()) {
    std::cerr << "[LiteRtLmEmbedding] Session has no backend attached.\n";
    return nullptr;
  }
  return conn;
}

}  // namespace edgekernel::litertlm

// ---------------------------------------------------------------------------
// Proxy implementations for Gluecodium-generated LiteRtLm class
// ---------------------------------------------------------------------------

namespace edgekernel::core::ai::litertlm {

namespace impl = ::edgekernel::litertlm;
using CKRuntime = ::edgekernel::core::runtime::EdgeKernelRuntime;
using SessionOptions = ::edgekernel::core::runtime::SessionOptions;
using ExecutionPriority = ::edgekernel::core::runtime::ExecutionPriority;

namespace {

// Returns the connector as its interface type while also owning the session
// created for it. Members are destroyed in reverse order: connector first.
template <typename Interface, typename Connector>
std::shared_ptr<Interface> share_with_session(
    std::shared_ptr<::edgekernel::core::runtime::InferenceSession> session,
    std::shared_ptr<Connector> connector) {
  struct Owned {
    std::shared_ptr<::edgekernel::core::runtime::InferenceSession> session;
    std::shared_ptr<Connector> connector;
  };
  auto owned =
      std::make_shared<Owned>(Owned{std::move(session), std::move(connector)});
  Interface* alias = owned->connector.get();
  return std::shared_ptr<Interface>(owned, alias);
}

}  // namespace

// ---------------------------------------------------------------------------
// Tier-1: session created and owned internally by the connector
// ---------------------------------------------------------------------------

std::shared_ptr<ChatCompletionConnector> LiteRtLm::make_chat_completion(
    const std::string& model_path, const AiSettings& settings) {
  auto session = CKRuntime::get_runtime()->create_session(
      model_path, SessionOptions{ExecutionPriority::INTERACTIVE, std::nullopt,
                                 false, std::nullopt});
  if (!session) return nullptr;

  auto conn = impl::LiteRtLmChatCompletion::make_internal(session, settings);
  if (!conn) return nullptr;

  return share_with_session<ChatCompletionConnector>(std::move(session),
                                                     std::move(conn));
}

std::shared_ptr<TextGenerationConnector> LiteRtLm::make_text_generation(
    const std::string& model_path, const AiSettings& settings) {
  auto session = CKRuntime::get_runtime()->create_session(
      model_path, SessionOptions{ExecutionPriority::INTERACTIVE, std::nullopt,
                                 false, std::nullopt});
  if (!session) return nullptr;

  auto conn = impl::LiteRtLmTextGeneration::make_internal(session, settings);
  if (!conn) return nullptr;

  return share_with_session<TextGenerationConnector>(std::move(session),
                                                     std::move(conn));
}

std::shared_ptr<EmbeddingGenerationConnector> LiteRtLm::make_embedding(
    const std::string& model_path, const AiSettings& settings) {
  auto session = CKRuntime::get_runtime()->create_session(
      model_path, SessionOptions{ExecutionPriority::INTERACTIVE, std::nullopt,
                                 false, std::nullopt});
  if (!session) return nullptr;

  auto conn = impl::LiteRtLmEmbedding::make_internal(session, settings);
  if (!conn) return nullptr;

  return share_with_session<EmbeddingGenerationConnector>(std::move(session),
                                                          std::move(conn));
}

// ---------------------------------------------------------------------------
// Tier-2: caller owns the explicit session and its lifecycle
// ---------------------------------------------------------------------------

std::shared_ptr<ChatCompletionConnector> LiteRtLm::make_chat_completion(
    const std::shared_ptr<::edgekernel::core::runtime::InferenceSession>&
        session,
    const AiSettings& settings) {
  return impl::LiteRtLmChatCompletion::make_internal(session, settings);
}

std::shared_ptr<TextGenerationConnector> LiteRtLm::make_text_generation(
    const std::shared_ptr<::edgekernel::core::runtime::InferenceSession>&
        session,
    const AiSettings& settings) {
  return impl::LiteRtLmTextGeneration::make_internal(session, settings);
}

std::shared_ptr<EmbeddingGenerationConnector> LiteRtLm::make_embedding(
    const std::shared_ptr<::edgekernel::core::runtime::InferenceSession>&
        session,
    const AiSettings& settings) {
  return impl::LiteRtLmEmbedding::make_internal(session, settings);
}

// ---------------------------------------------------------------------------
// Static make methods for concrete proxy classes (Tier-2 only)
// ---------------------------------------------------------------------------

std::shared_ptr<LiteRtLmChatCompletion> LiteRtLmChatCompletion::make(
    const std::shared_ptr<::edgekernel::core::runtime::InferenceSession>&
        session,
    const AiSettings& settings) {
  return impl::LiteRtLmChatCompletion::make_internal(session, settings);
}

std::shared_ptr<LiteRtLmTextGeneration> LiteRtLmTextGeneration::make(
    const std::shared_ptr<::edgekernel::core::runtime::InferenceSession>&
        session,
    const AiSettings& settings) {
  return impl::LiteRtLmTextGeneration::make_internal(session, settings);
}

std::shared_ptr<LiteRtLmEmbedding> LiteRtLmEmbedding::make(
    const std::shared_ptr<::edgekernel::core::runtime::InferenceSession>&
        session,
    const AiSettings& settings) {
  return impl::LiteRtLmEmbedding::make_internal(session, settings);
}

}  // namespace edgekernel::core::ai::litertlm
