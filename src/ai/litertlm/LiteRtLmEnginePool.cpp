#include "LiteRtLmEnginePool.h"

#ifdef CK_WITH_LITERTLM
#include "LiteRtLmBackendResolver.h"
#include "LiteRtLmUtils.h"

#ifdef CK_LITERTLM_SHARED
#include "runtime/util/logging.h"
#if defined(__ANDROID__)
#include <jni.h>
#endif
#endif

#include "runtime/conversation/conversation.h"
#include "runtime/engine/engine_factory.h"
#include "runtime/engine/engine_settings.h"
#include "runtime/executor/llm_executor_settings.h"

#include "absl/log/log.h"
#include <nlohmann/json.hpp>

#include <cassert>
#include <cerrno>
#include <cstring>
#include <optional>
#include <stdexcept>
#include <thread>

#if defined(__unix__) || defined(__APPLE__)
#include <sys/wait.h>
#include <unistd.h>
#endif
#if defined(__linux__)
#include <sys/prctl.h>
#include <time.h>
#endif

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif
#if defined(__APPLE__) && defined(TARGET_OS_OSX) && TARGET_OS_OSX
#include <dlfcn.h>
#include <mach-o/dyld.h>
#endif
#if defined(_WIN32)
#include <excpt.h>
#endif

namespace cortexkernel::litertlm {

// ─── LiteRtLmEngineKey ────────────────────────────────────────────────────────

bool LiteRtLmEngineKey::operator==(const LiteRtLmEngineKey& o) const noexcept {
  return modelPath == o.modelPath && accelerator == o.accelerator &&
         enableVision == o.enableVision && enableAudio == o.enableAudio &&
         visionAccelerator == o.visionAccelerator &&
         audioAccelerator == o.audioAccelerator;
}

LiteRtLmEngineKey LiteRtLmEngineKey::fromConfig(const EngineConfig& config) {
  return {config.modelPath,        config.accelerator,
          config.enableVision,     config.enableAudio,
          config.visionAccelerator, config.audioAccelerator};
}

std::size_t LiteRtLmEngineKeyHash::operator()(const LiteRtLmEngineKey& k) const noexcept {
  std::size_t h = std::hash<std::string>{}(k.modelPath);
  mixHash(h, std::hash<int>{}(static_cast<int>(k.accelerator)));
  mixHash(h, std::hash<bool>{}(k.enableVision));
  mixHash(h, std::hash<bool>{}(k.enableAudio));
  mixHash(h, std::hash<int>{}(static_cast<int>(k.visionAccelerator)));
  mixHash(h, std::hash<int>{}(static_cast<int>(k.audioAccelerator)));
  return h;
}

// ─── Engine creation helpers ─────────────────────────────────────────────────

// Build EngineSettings for a specific combination of backend flags.
// Uses std::optional<Backend> for vision/audio so the 3-tier fallback can
// pass std::nullopt to get text-only settings without a separate overload.
static absl::StatusOr<::litert::lm::EngineSettings> buildEngineSettings(
    const std::string& model_path,
    ::litert::lm::Backend text_backend,
    bool enable_vision,
    ::litert::lm::Backend vision_backend,
    bool enable_audio,
    ::litert::lm::Backend audio_backend,
    bool enable_speculative_decoding = false) {
  auto assets = ::litert::lm::ModelAssets::Create(model_path);
  if (!assets.ok()) return assets.status();

  std::optional<::litert::lm::Backend> vision_opt =
      enable_vision ? std::optional<::litert::lm::Backend>{vision_backend} : std::nullopt;
  std::optional<::litert::lm::Backend> audio_opt =
      enable_audio ? std::optional<::litert::lm::Backend>{audio_backend} : std::nullopt;

  auto settings = ::litert::lm::EngineSettings::CreateDefault(
      std::move(*assets), text_backend, vision_opt, audio_opt);
  if (!settings.ok()) return settings;

  if (enable_speculative_decoding) {
    ::litert::lm::AdvancedSettings adv;
    if (const auto& existing =
            settings->GetMainExecutorSettings().GetAdvancedSettings();
        existing.has_value()) {
      adv = *existing;
    }
    adv.enable_speculative_decoding = true;
    settings->GetMutableMainExecutorSettings().SetAdvancedSettings(adv);
  }

  return settings;
}

// ─── Vision probe — catches Fail-mode-B ──────────────────────────────────────
// Fail-mode-B: Engine::CreateEngine returns ok but inference silently fails
// (e.g. Pixel 8 Pro / Tensor G3: no OpenCL, GPU executor initialises but
// SIGSEGV's at first SendMessage). CreateEngine status check alone is not enough.
//
// The probe creates a temporary Conversation, sends a 1×1 JPEG image, and
// checks whether the vision executor returns a valid response. The probe
// Conversation is discarded immediately after; it does not affect inference state.
//
// Audio executor is NOT probed — it always runs on CPU, and CPU failures are
// caught at Engine::CreateEngine time (no silent-failure mode for CPU audio).
// CPU vision executors are similarly safe: not probed (see probeVisionExecutor).
//
// Probe image: minimal 1×1 white JPEG (JFIF 1.01, 72dpi, 3-component baseline).
// Verified with: echo "<base64>" | base64 -d | file -
// Used by probeVisionExecutorInner on Linux, Android, Windows, and macOS.
// Not compiled on iOS (vision defaulted off there — no inference attempt made).
#if !defined(__APPLE__) || (defined(TARGET_OS_OSX) && TARGET_OS_OSX)
static const char kProbeImageBase64[] =
    "/9j/4AAQSkZJRgABAQEASABIAAD/2wBDAAgGBgcGBQgHBwcJCQgKDBQNDAsLDB"
    "kSEw8UHRofHh0aHBwgJC4nICIsIxwcKDcpLDAxNDQ0Hyc5PTgyPC4zNDL/2wBD"
    "AQkJCQwLDBgNDRgyIRwhMjIyMjIyMjIyMjIyMjIyMjIyMjIyMjIyMjIyMjIyMj"
    "IyMjIyMjIyMjIyMjIyMjL/wAARCAABAAEDASIAAhEBAxEB/8QAFgABAQEAAAAA"
    "AAAAAAAAAAAAAAcH/xAAUEAEAAAAAAAAAAAAAAAAAAAAA/8QAFAEBAAAAAAAAAA"
    "AAAAAAAAAAP/8QAFBEBAAAAAAAAAAAAAAAAAAAAAP/aAAwDAQACEQMRAD8AKwAB/9k=";
#endif  // !defined(__APPLE__) || macOS

// Inner probe: runs inline.
//   Linux/Android: wrapped by probeVisionExecutor() in a forked subprocess.
//   macOS: called inline after GPU plugin presence check (GPU+GPU shares Metal
//           context — no fork needed, no cross-context crash risk).
//   Windows: called inline, wrapped in __try/__except for SEH crash isolation.
//   iOS: NOT compiled — vision is zeroed out in resolveBackends on iOS.
#if !defined(__APPLE__) || (defined(TARGET_OS_OSX) && TARGET_OS_OSX)
static absl::Status probeVisionExecutorInner(::litert::lm::Engine& engine) {
  ::litert::lm::SessionConfig sc = ::litert::lm::SessionConfig::CreateDefault();
  sc.SetVisionModalityEnabled(true);

  auto conv_config = ::litert::lm::ConversationConfig::Builder()
                         .SetSessionConfig(sc)
                         .Build(engine);
  if (!conv_config.ok()) {
    return absl::InternalError(
        std::string("vision probe: ConversationConfig build failed: ") +
        std::string(conv_config.status().message()));
  }

  auto conv = ::litert::lm::Conversation::Create(engine, *conv_config);
  if (!conv.ok()) {
    return absl::InternalError(
        std::string("vision probe: Conversation::Create failed: ") +
        std::string(conv.status().message()));
  }

  ::litert::lm::Message probe_msg;
  probe_msg["role"] = "user";
  probe_msg["content"] = nlohmann::ordered_json::array();
  probe_msg["content"].push_back({{"type", "text"}, {"text", "x"}});
  probe_msg["content"].push_back({{"type", "image"}, {"blob", kProbeImageBase64}});

  auto result = (*conv)->SendMessage(probe_msg);
  if (!result.ok()) {
    return absl::InternalError(
        std::string("vision probe: inference failed: ") +
        std::string(result.status().message()));
  }

  return absl::OkStatus();
}
#endif  // !defined(__APPLE__) || macOS

// Safe probe wrapper.
//
// On Linux/Android, runs probeVisionExecutorInner in a forked subprocess so a
// GPU driver SIGSEGV (Fail-mode-B) does not kill the host process.  The child
// calls _exit() immediately after the probe — no destructors, no JVM interaction.
//
// Fork safety rationale:
//   • The engine has zero active inference threads here (freshly created by
//     EngineFactory::CreateDefault; all init locks released before this call).
//     No engine-internal mutexes are held by foreign threads → no child deadlock.
//   • probeVisionExecutorInner is pure C++ (no JNI calls), so the JVM's
//     internal threads and locks do not affect it.
//   • Tombstone generation is suppressed in the child via PR_SET_DUMPABLE.
//   • A 15 s watchdog kills the child if the GPU driver deadlocks.
//
// On macOS, fork() after Metal is UB.  Two-layer design:
//   Layer 1 (hard gate, in defaultCreator): GPU plugin presence check runs
//     UNCONDITIONALLY before this function is even called. If the plugin is
//     absent, visionBackend is zeroed and we never reach probeVisionExecutor.
//   Layer 2 (this function, called only when probeMultimodalOnInit=true):
//     Plugin was found → run probeVisionExecutorInner inline to detect corrupt
//     dylib, ABI mismatch, or driver version Fail-mode-B. GPU+GPU shares the
//     same Metal context — no cross-context crash, no fork needed.
//
// On iOS: resolveBackends zeroes visionBackend → this function is never called.
//
// On Windows: inline probe wrapped in SEH (__try/__except) to isolate GPU driver
// crashes from the host process.
//
// CPU vision executors are NOT probed here: CPU failures are caught at
// EngineFactory::CreateDefault time; Fail-mode-B only occurs with GPU executors.
static absl::Status probeVisionExecutor(::litert::lm::Engine& engine) {
#if defined(__APPLE__) && defined(TARGET_OS_OSX) && TARGET_OS_OSX
  // macOS: fork+Metal/WebGPU = UB. Layer 1 (hard gate in defaultCreator)
  // confirmed libLiteRtWebGpuAccelerator.dylib is loadable before reaching here.
  // Layer 2: 1×1 pixel dry inference inline — WebGPU vision and Metal text use
  // separate GPU contexts, so no Metal conflict and no fork needed.
  // Catches: corrupt dylib, unsupported WebGPU hardware, model incompatibility.
  return probeVisionExecutorInner(engine);
#elif defined(__linux__)
  pid_t pid = ::fork();
  if (pid < 0) {
    ABSL_LOG(WARNING)
        << "[CortexKernel] vision probe: fork() failed (" << ::strerror(errno)
        << "); running probe inline — a GPU driver SIGSEGV here will kill the process.";
    return probeVisionExecutorInner(engine);
  }
  if (pid == 0) {
    // Child: suppress tombstones, die if parent dies, run probe, exit immediately.
    ::prctl(PR_SET_DUMPABLE, 0);
    ::prctl(PR_SET_PDEATHSIG, SIGKILL);
    auto s = probeVisionExecutorInner(engine);
    ::_exit(s.ok() ? 0 : 1);
  }
  // Parent: poll waitpid up to 15 s — handles GPU driver deadlocks.
  constexpr int kTimeoutMs = 15000;
  constexpr int kPollIntervalMs = 50;
  for (int elapsed = 0; elapsed < kTimeoutMs; elapsed += kPollIntervalMs) {
    int wstatus = 0;
    pid_t w = ::waitpid(pid, &wstatus, WNOHANG);
    if (w == pid) {
      if (WIFSIGNALED(wstatus)) {
        return absl::InternalError(
            "vision probe: GPU executor crashed (signal " +
            std::to_string(WTERMSIG(wstatus)) +
            ") — GPU vision unavailable on this device (no OpenCL / broken driver).");
      }
      return (WIFEXITED(wstatus) && WEXITSTATUS(wstatus) == 0)
                 ? absl::OkStatus()
                 : absl::InternalError("vision probe: inference failed in subprocess.");
    }
    if (w < 0 && errno != EINTR) {
      ::kill(pid, SIGKILL);
      ::waitpid(pid, nullptr, 0);
      return absl::InternalError("vision probe: waitpid error.");
    }
    ::timespec ts{0, static_cast<long>(kPollIntervalMs) * 1'000'000L};
    ::nanosleep(&ts, nullptr);
  }
  ABSL_LOG(WARNING)
      << "[CortexKernel] vision probe: subprocess timed out after "
      << kTimeoutMs << " ms — killing and falling back to CPU vision.";
  ::kill(pid, SIGKILL);
  ::waitpid(pid, nullptr, 0);
  return absl::InternalError("vision probe: timed out (GPU driver may be deadlocked).");
#elif defined(_WIN32)
  // Windows: no fork() — wrap inline probe in SEH to isolate GPU driver crashes.
  __try {
    return probeVisionExecutorInner(engine);
  } __except (EXCEPTION_EXECUTE_HANDLER) {
    return absl::InternalError(
        "vision probe: GPU executor raised a structured exception (SEH) — "
        "GPU vision unavailable on this device (broken driver or unsupported hardware).");
  }
#else
  // Other non-Linux, non-Apple, non-Windows platforms: inline probe.
  return probeVisionExecutorInner(engine);
#endif
}

// ─── Default EngineCreator (capability-aware with Fail-mode-B probe) ─────────
//
// Design:
//   1. Detect which modality sections the model file actually contains.
//   2. Apply app-needs gates: don't load a vision/audio executor when the model
//      file doesn't have the corresponding section (saves memory and avoids
//      spurious creation failures).
//   3. Iterate over the text-backend fallback chain (e.g. [GPU, CPU]).
//   4. For GPU vision: run the forked probe to detect Fail-mode-B.
//   5. On probe failure or creation failure: fall back to CPU vision, then
//      text-only (when allowModalityFallback=true).
//
// Concurrency note: concurrent requests for the SAME key are serialised — the
// second caller sees the LOADING entry and waits on loadFuture.  Different keys
// that converge on the same effective config produce separate pool entries; pool
// eviction keeps at most maxLoadedModels engines resident.

static absl::StatusOr<EngineCreationResult> defaultCreator(const EngineConfig& cfg) {
  using Backend = ::litert::lm::Backend;

  // ── Step 1: Detect model capabilities ──────────────────────────────────────
  const ModelCapabilities caps = detectModelCapabilities(cfg.modelPath);

  if (cfg.enableVision && !caps.hasVision) {
    ABSL_LOG(INFO) << "[CortexKernel] enableVision=true but model has no vision sections. "
                   << "Vision will be unavailable.";
  }
  if (cfg.enableAudio && !caps.hasAudio) {
    ABSL_LOG(INFO) << "[CortexKernel] enableAudio=true but model has no audio sections. "
                   << "Audio will be unavailable.";
  }
  if (cfg.enableAudio && caps.hasAudio &&
      cfg.audioAccelerator !=
          com::cortexswarm::cortexkernel::ai::litertlm::LiteRtLmAccelerator::CPU) {
    ABSL_LOG(WARNING) << "[CortexKernel] audioAccelerator is not CPU, but the LiteRT-LM audio "
                      << "executor always runs on CPU. Overriding to CPU.";
  }

  // ── Step 2: Resolve backends ────────────────────────────────────────────────
  ResolvedBackends resolved = resolveBackends(cfg, caps);

#if defined(__APPLE__) && defined(TARGET_OS_OSX) && TARGET_OS_OSX
  // ── macOS vision safety override ─────────────────────────────────────────
  //
  // LiteRT-LM 0.10.2 prebuilt on macOS: GPU text + any vision = SIGSEGV.
  //
  //   GPU text + GPU vision: VisionAdapter::Initialize uses generic GPU options
  //     (not WebGPU). The default GPU plugin (libLiteRtGpuAccelerator.dylib,
  //     OpenCL/ml_drift) is not shipped on macOS (Android/Linux only). The
  //     adapter init crashes or returns a hard error, and subsequent inference
  //     with an uninitialised adapter SIGSEGVs.
  //
  //   GPU text + CPU vision: Fail-mode-B. Metal (text executor) allocates KV-cache
  //     buffers in GPU-managed memory. The CPU vision output copy writes into those
  //     buffers without Metal synchronisation → SIGSEGV at first image inference.
  //
  // Only safe combination: CPU text + CPU vision (no Metal involvement).
  // When vision is requested and GPU is in the text chain, override both to CPU.
  // Text runs on XNNPACK/CPU — on Apple Silicon M-series, 2B models run at
  // 10-30 tok/s on CPU, which is acceptable for vision-enabled sessions.
  if (resolved.visionBackend.has_value()) {
    const bool gpu_in_chain = std::any_of(
        resolved.textChain.begin(), resolved.textChain.end(),
        [](Backend b) { return b != Backend::CPU; });
    if (gpu_in_chain) {
      ABSL_LOG(INFO) << "[CortexKernel] macOS: overriding GPU text → CPU for "
                        "vision (GPU+vision not supported in LiteRT-LM 0.10.2 prebuilt). "
                        "Text inference will run on CPU for this session.";
      resolved.textChain = {Backend::CPU};
    }
    resolved.visionBackend = Backend::CPU;
  }
#endif

  // ── Step 3: Attempt engine creation through text fallback chain ────────────
  // tryCreate tries each backend in resolved.textChain in order, stopping at
  // the first success.  Returns the created engine, or the last error.
  auto tryCreate =
      [&](std::optional<Backend> vision_opt, std::optional<Backend> audio_opt)
      -> absl::StatusOr<std::unique_ptr<::litert::lm::Engine>> {
    if (resolved.textChain.empty()) {
      return absl::InternalError("backend chain is empty");
    }
    absl::Status last;
    for (const Backend tb : resolved.textChain) {
      auto settings = buildEngineSettings(
          cfg.modelPath, tb,
          vision_opt.has_value(), vision_opt.value_or(Backend::CPU),
          audio_opt.has_value(), audio_opt.value_or(Backend::CPU),
          cfg.enableSpeculativeDecoding && caps.hasMtpDrafter);
      if (!settings.ok()) {
        last = settings.status();
        continue;
      }
      auto eng = ::litert::lm::EngineFactory::CreateDefault(std::move(*settings));
      if (eng.ok()) return eng;
      last = eng.status();
      if (!cfg.allowFallback) break;
    }
    return last;
  };

  bool probeActuallyRan = false;

  // ── Case A: text-only request (no modality sections or none requested) ──────
  if (!resolved.visionBackend.has_value() && !resolved.audioBackend.has_value()) {
    auto eng = tryCreate(std::nullopt, std::nullopt);
    if (!eng.ok()) return eng.status();
    ABSL_LOG(INFO) << "[CortexKernel] Text-only engine created.";
    return EngineCreationResult{std::move(*eng), EngineCreationTier::REQUESTED,
                                false, false, false, caps};
  }

  // ── Case B: multimodal request ──────────────────────────────────────────────
  {
    auto eng = tryCreate(resolved.visionBackend, resolved.audioBackend);
    if (eng.ok()) {
      // Probe for Fail-mode-B: GPU executor initialises but crashes at inference.
      // CPU vision: on Linux/Android failures are caught at EngineFactory::CreateDefault time.
      // On macOS, resolved.visionBackend is Backend::CPU (overridden above), so
      // visionUsesGpu=false and the probe is skipped — no fork+Metal UB risk.
      const bool visionUsesGpu = resolved.visionBackend.has_value() &&
                                  resolved.visionBackend.value() != Backend::CPU;
      if (visionUsesGpu && cfg.probeMultimodalOnInit) {
        probeActuallyRan = true;
        auto probe = probeVisionExecutor(**eng);
        if (probe.ok()) {
          ABSL_LOG(INFO) << "[CortexKernel] Engine created with requested backends. "
                            "Vision probe passed.";
          return EngineCreationResult{
              std::move(*eng), EngineCreationTier::REQUESTED,
              resolved.visionBackend.has_value(), resolved.audioBackend.has_value(),
              probeActuallyRan, caps};
        }
        ABSL_LOG(WARNING) << "[CortexKernel] Vision probe failed (" << probe.message()
                          << "). Falling back to CPU vision.";
        // Fall through to CPU vision fallback.
      } else {
        return EngineCreationResult{
            std::move(*eng), EngineCreationTier::REQUESTED,
            resolved.visionBackend.has_value(), resolved.audioBackend.has_value(),
            probeActuallyRan, caps};
      }
    } else {
      ABSL_LOG(WARNING) << "[CortexKernel] Engine creation with requested modality backends "
                        << "failed: " << eng.status().message();
    }
  }

  if (!cfg.allowModalityFallback) {
    return absl::InternalError(
        "Engine creation failed and allowModalityFallback=false");
  }

  // ── Tier 2: CPU vision (probe failed or GPU vision creation failed) ─────────
  if (resolved.visionBackend.has_value()) {
    auto eng2 = tryCreate(
        std::optional<Backend>{Backend::CPU}, resolved.audioBackend);
    if (eng2.ok()) {
      ABSL_LOG(WARNING) << "[CortexKernel] GPU vision unavailable; using CPU vision (Tier 2).";
      return EngineCreationResult{
          std::move(*eng2), EngineCreationTier::CPU_MODALITIES,
          true, resolved.audioBackend.has_value(), probeActuallyRan, caps};
    }
    ABSL_LOG(WARNING) << "[CortexKernel] CPU vision also failed: "
                      << eng2.status().message();
  }

  // ── Tier 3: text only ──────────────────────────────────────────────────────
  auto eng3 = tryCreate(std::nullopt, std::nullopt);
  if (eng3.ok()) {
    ABSL_LOG(WARNING) << "[CortexKernel] All modality backends failed. Running text-only "
                      << "(Tier 3). Image/audio content will be rejected at inference time.";
    return EngineCreationResult{std::move(*eng3), EngineCreationTier::TEXT_ONLY,
                                false, false, probeActuallyRan, caps};
  }
  ABSL_LOG(ERROR) << "[CortexKernel] Tier 3 (text-only) failed: "
                  << eng3.status().message()
                  << " — model file may be corrupt or incompatible.";
  return eng3.status();
}

// ─── LiteRtLmEnginePool ────────────────────────────────────────────────────────

LiteRtLmEnginePool::LiteRtLmEnginePool(LiteRtLmEnginePoolConfig config)
    : config_(config), creator_(defaultCreator) {}

// Backward-compatible constructor: wraps the public EngineCreator (returns unique_ptr<Engine>)
// into the internal EngineCreatorEx (returns EngineCreationResult with REQUESTED tier).
LiteRtLmEnginePool::LiteRtLmEnginePool(LiteRtLmEnginePoolConfig config, EngineCreator creator)
    : config_(config),
      creator_([c = std::move(creator)](const EngineConfig& cfg)
               -> absl::StatusOr<EngineCreationResult> {
        auto result = c(cfg);
        if (!result.ok()) return result.status();
        return EngineCreationResult{std::move(*result), EngineCreationTier::REQUESTED,
                                    cfg.enableVision, cfg.enableAudio, false, {}};
      }) {}

LiteRtLmEnginePool::~LiteRtLmEnginePool() {
  // Collect all in-flight load futures before tearing down. Detached threads
  // hold `this` and will access mutex_ / entries_ when they complete; we must
  // not destroy the pool while they are still running.
  std::vector<std::shared_future<absl::Status>> pending;
  {
    std::lock_guard<std::mutex> lk(mutex_);
    for (auto& [k, e] : entries_) {
      if (e->state == LiteRtLmEngineState::LOADING && e->loadFuture.valid()) {
        pending.push_back(e->loadFuture);
      }
    }
  }
  for (auto& f : pending) {
    f.wait();
  }
}

int LiteRtLmEnginePool::activeEngineCountLocked() const {
  int count = 0;
  for (const auto& [k, e] : entries_) {
    if (e->state == LiteRtLmEngineState::LOADING || e->state == LiteRtLmEngineState::LOADED ||
        e->state == LiteRtLmEngineState::IDLE) {
      ++count;
    }
  }
  return count;
}

LiteRtLmEngineEntry* LiteRtLmEnginePool::findLruIdleEntryLocked() const {
  LiteRtLmEngineEntry* lru = nullptr;
  for (const auto& [k, e] : entries_) {
    if (e->state == LiteRtLmEngineState::IDLE) {
      if (!lru || e->lastUsed < lru->lastUsed) {
        lru = e.get();
      }
    }
  }
  return lru;
}

void LiteRtLmEnginePool::evictEntryLocked(LiteRtLmEngineEntry* entry) {
  // Caller must hold mutex_, entry->state must be IDLE.
  LiteRtLmEngineKey keyCopy = entry->key;
  entry->state = LiteRtLmEngineState::EVICTING;
  entry->engine.reset();
  entries_.erase(keyCopy);
  // entry is dangling after erase — do not access.
}

void LiteRtLmEnginePool::evictLruIfAtCapacityLocked() {
  if (activeEngineCountLocked() < config_.maxLoadedModels) return;
  LiteRtLmEngineEntry* lru = findLruIdleEntryLocked();
  if (!lru) return;  // all engines in use; caller must handle
  evictEntryLocked(lru);
}

std::shared_future<absl::Status> LiteRtLmEnginePool::startLoadingLocked(
    LiteRtLmEngineEntry* entry) {
  // Caller holds mutex_. Entry state must be set to LOADING before this call.
  std::promise<absl::Status> promise;
  auto shared = promise.get_future().share();
  entry->loadFuture = shared;

  std::thread([this, entry, p = std::move(promise)]() mutable {
    absl::StatusOr<EngineCreationResult> result;
    try {
      result = creator_(entry->config);
    } catch (const std::bad_optional_access&) {
      result = absl::InternalError("engine creation threw bad_optional_access");
    } catch (const std::exception& ex) {
      result = absl::InternalError(std::string("engine creation threw: ") + ex.what());
    }

    absl::Status finalStatus;
    {
      std::lock_guard<std::mutex> lk(mutex_);
      bool cancelled = entry->pendingEviction;
      if (result.ok() && !cancelled) {
        entry->engine = std::move(result->engine);
        entry->creationTier = result->tier;
        entry->visionAvailable = result->visionAvailable;
        entry->audioAvailable = result->audioAvailable;
        entry->probeActuallyRan = result->probeActuallyRan;
        entry->modelCapabilities = result->modelCapabilities;
        entry->state = LiteRtLmEngineState::IDLE;
        entry->lastUsed = std::chrono::steady_clock::now();
        entry->loadFuture = {};
        finalStatus = absl::OkStatus();
      } else {
        entry->state = LiteRtLmEngineState::UNLOADED;
        entry->engine.reset();
        entry->loadFuture = {};
        LiteRtLmEngineKey keyCopy = entry->key;
        entries_.erase(keyCopy);  // entry is dangling after this
        finalStatus = cancelled ? absl::CancelledError("engine evicted during load")
                                : result.status();
      }
    }
    p.set_value(finalStatus);
  }).detach();

  return shared;
}

absl::StatusOr<LiteRtLmEngineLease> LiteRtLmEnginePool::acquireEngine(
    const LiteRtLmEngineKey& key, const EngineConfig& config) {
  std::shared_future<absl::Status> future;

  {
    std::lock_guard<std::mutex> lock(mutex_);

    auto it = entries_.find(key);
    if (it != entries_.end()) {
      LiteRtLmEngineEntry* entry = it->second.get();

      switch (entry->state) {
        case LiteRtLmEngineState::LOADED:
        case LiteRtLmEngineState::IDLE:
          entry->refCount.fetch_add(1, std::memory_order_relaxed);
          entry->state = LiteRtLmEngineState::LOADED;
          entry->lastUsed = std::chrono::steady_clock::now();
          return LiteRtLmEngineLease(entry, this);

        case LiteRtLmEngineState::LOADING:
          future = entry->loadFuture;
          break;

        case LiteRtLmEngineState::EVICTING:
          return absl::UnavailableError("engine is being evicted");

        case LiteRtLmEngineState::UNLOADED:
          // Prior load failed; remove stale entry and reload below.
          entries_.erase(it);
          break;
      }
    }

    if (!future.valid()) {
      // Must load: check capacity first.
      evictLruIfAtCapacityLocked();

      if (activeEngineCountLocked() >= config_.maxLoadedModels) {
        return absl::ResourceExhaustedError(
            "engine pool at capacity, all engines in use");
      }

      auto& entryPtr = entries_[key];
      entryPtr = std::make_unique<LiteRtLmEngineEntry>();
      LiteRtLmEngineEntry* entry = entryPtr.get();
      entry->key = key;
      entry->config = config;
      entry->state = LiteRtLmEngineState::LOADING;

      future = startLoadingLocked(entry);
    }
  }

  // Wait for load outside the lock.
  absl::Status status = future.get();
  if (!status.ok()) return status;

  // Re-acquire lock to increment refCount and transition IDLE → LOADED.
  {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = entries_.find(key);
    if (it == entries_.end()) {
      return absl::UnavailableError("engine entry removed after load");
    }
    LiteRtLmEngineEntry* entry = it->second.get();
    if (entry->state != LiteRtLmEngineState::IDLE && entry->state != LiteRtLmEngineState::LOADED) {
      return absl::UnavailableError("unexpected engine state after load");
    }
    entry->refCount.fetch_add(1, std::memory_order_relaxed);
    entry->state = LiteRtLmEngineState::LOADED;
    entry->lastUsed = std::chrono::steady_clock::now();
    return LiteRtLmEngineLease(entry, this);
  }
}

void LiteRtLmEnginePool::preloadEngine(const LiteRtLmEngineKey& key, const EngineConfig& config) {
  std::lock_guard<std::mutex> lock(mutex_);

  auto it = entries_.find(key);
  if (it != entries_.end()) {
    LiteRtLmEngineState s = it->second->state;
    if (s == LiteRtLmEngineState::LOADING || s == LiteRtLmEngineState::LOADED ||
        s == LiteRtLmEngineState::IDLE) {
      return;  // already loading or loaded
    }
    if (s == LiteRtLmEngineState::UNLOADED) {
      entries_.erase(it);
    }
  }

  evictLruIfAtCapacityLocked();
  if (activeEngineCountLocked() >= config_.maxLoadedModels) return;

  auto& entryPtr = entries_[key];
  entryPtr = std::make_unique<LiteRtLmEngineEntry>();
  LiteRtLmEngineEntry* entry = entryPtr.get();
  entry->key = key;
  entry->config = config;
  entry->state = LiteRtLmEngineState::LOADING;

  startLoadingLocked(entry);
}

void LiteRtLmEnginePool::evictEngine(const LiteRtLmEngineKey& key) {
  std::shared_future<absl::Status> loadFuture;

  {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = entries_.find(key);
    if (it == entries_.end()) return;
    LiteRtLmEngineEntry* entry = it->second.get();

    switch (entry->state) {
      case LiteRtLmEngineState::IDLE:
        evictEntryLocked(entry);
        return;

      case LiteRtLmEngineState::LOADED:
        // Defer: evict when last lease is released.
        entry->pendingEviction = true;
        return;

      case LiteRtLmEngineState::LOADING:
        // Mark for eviction; loading thread will handle it.
        entry->pendingEviction = true;
        loadFuture = entry->loadFuture;
        break;

      case LiteRtLmEngineState::UNLOADED:
      case LiteRtLmEngineState::EVICTING:
        return;
    }
  }

  // Wait for load to complete if LOADING (cancel not supported in LiteRT-LM 0.10.2).
  if (loadFuture.valid()) {
    loadFuture.get();
    // Loading thread detected pendingEviction and cleaned up.
  }
}

void LiteRtLmEnginePool::evictAllIdle() {
  std::lock_guard<std::mutex> lock(mutex_);
  std::vector<LiteRtLmEngineEntry*> toEvict;
  for (const auto& [k, e] : entries_) {
    if (e->state == LiteRtLmEngineState::IDLE) {
      toEvict.push_back(e.get());
    }
  }
  for (auto* entry : toEvict) {
    evictEntryLocked(entry);
  }
}

void LiteRtLmEnginePool::onMemoryPressure() { evictAllIdle(); }

void LiteRtLmEnginePool::releaseLease(LiteRtLmEngineEntry* entry) {
  // Move the decrement inside the lock so there is no window where refCount==0
  // but state==LOADED outside mutex protection. While a lease exists the entry
  // cannot be evicted (eviction targets only IDLE; state stays LOADED until we
  // transition it here), so entry is guaranteed alive when we enter this call.
  std::lock_guard<std::mutex> lock(mutex_);

  auto it = entries_.find(entry->key);
  if (it == entries_.end() || it->second.get() != entry) return;

  int prev = entry->refCount.fetch_sub(1, std::memory_order_acq_rel);
  if (prev != 1) return;  // other leases remain; stay LOADED

  if (entry->pendingEviction) {
    LiteRtLmEngineKey keyCopy = entry->key;
    entry->engine.reset();
    entries_.erase(keyCopy);
    // entry is dangling after erase
  } else {
    entry->state = LiteRtLmEngineState::IDLE;
    entry->lastUsed = std::chrono::steady_clock::now();
  }
}

LiteRtLmEngineState LiteRtLmEnginePool::engineState(const LiteRtLmEngineKey& key) const {
  std::lock_guard<std::mutex> lock(mutex_);
  auto it = entries_.find(key);
  if (it == entries_.end()) return LiteRtLmEngineState::UNLOADED;
  return it->second->state;
}

int LiteRtLmEnginePool::engineRefCount(const LiteRtLmEngineKey& key) const {
  std::lock_guard<std::mutex> lock(mutex_);
  auto it = entries_.find(key);
  if (it == entries_.end()) return 0;
  return it->second->refCount.load(std::memory_order_relaxed);
}

std::vector<LiteRtLmEngineKey> LiteRtLmEnginePool::loadedEngineKeys() const {
  std::lock_guard<std::mutex> lock(mutex_);
  std::vector<LiteRtLmEngineKey> keys;
  for (const auto& [k, e] : entries_) {
    if (e->state == LiteRtLmEngineState::LOADED || e->state == LiteRtLmEngineState::IDLE) {
      keys.push_back(k);
    }
  }
  return keys;
}

EngineCreationTier LiteRtLmEnginePool::creationTier(const LiteRtLmEngineKey& key) const {
  std::lock_guard<std::mutex> lock(mutex_);
  auto it = entries_.find(key);
  if (it == entries_.end()) return EngineCreationTier::REQUESTED;
  return it->second->creationTier;
}

bool LiteRtLmEnginePool::visionAvailable(
    const LiteRtLmEngineKey& key, bool configDefault) const {
  std::lock_guard<std::mutex> lock(mutex_);
  auto it = entries_.find(key);
  if (it == entries_.end()) return configDefault;
  const auto& e = *it->second;
  if (e.state == LiteRtLmEngineState::LOADED || e.state == LiteRtLmEngineState::IDLE) {
    return e.visionAvailable;
  }
  return configDefault;
}

bool LiteRtLmEnginePool::audioAvailable(
    const LiteRtLmEngineKey& key, bool configDefault) const {
  std::lock_guard<std::mutex> lock(mutex_);
  auto it = entries_.find(key);
  if (it == entries_.end()) return configDefault;
  const auto& e = *it->second;
  if (e.state == LiteRtLmEngineState::LOADED || e.state == LiteRtLmEngineState::IDLE) {
    return e.audioAvailable;
  }
  return configDefault;
}

bool LiteRtLmEnginePool::probeActuallyRan(const LiteRtLmEngineKey& key) const {
  std::lock_guard<std::mutex> lock(mutex_);
  auto it = entries_.find(key);
  if (it == entries_.end()) return false;
  return it->second->probeActuallyRan;
}

ModelCapabilities LiteRtLmEnginePool::modelCapabilities(const LiteRtLmEngineKey& key) const {
  std::lock_guard<std::mutex> lock(mutex_);
  auto it = entries_.find(key);
  if (it == entries_.end()) return {};
  return it->second->modelCapabilities;
}

}  // namespace cortexkernel::litertlm

// ─── Default log level for shared-library builds ─────────────────────────────
// Suppress verbose LiteRT-LM initialisation output (jinja_prompt_template,
// section listings, threadpool messages) on Android and iOS, where this library
// is loaded as a shared library by the host application.
//
// Android: JNI_OnLoad fires when System.loadLibrary completes — before any
// engine creation, so the level is set before the first noisy log line.
//
// iOS / other Apple (Xcode builds): __attribute__((constructor)) fires at
// dynamic-library load time, providing the same guarantee.
//
// macOS cmake builds produce a static library.  The eval binary (and any other
// binary that cares about log level) sets the level explicitly in its main().
#ifdef CK_LITERTLM_SHARED
#if defined(__ANDROID__)
extern "C" JNIEXPORT jint JNI_OnLoad(JavaVM* /*vm*/, void* /*reserved*/) {
  litert::lm::SetMinLogSeverity(litert::lm::LogSeverity::kError);
  return JNI_VERSION_1_6;
}
#else
__attribute__((constructor)) static void CortexKernelInitLiteRtLmLogLevel() {
  litert::lm::SetMinLogSeverity(litert::lm::LogSeverity::kError);
}
#endif
#endif  // CK_LITERTLM_SHARED

#endif  // CK_WITH_LITERTLM
