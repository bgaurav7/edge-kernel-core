#include "LiteRtLmEnginePool.h"

#ifdef CK_WITH_LITERTLM
#include "LiteRtLmUtils.h"

#ifdef CK_LITERTLM_SHARED
#include "c/litert_lm_logging.h"
#if defined(__ANDROID__)
#include <jni.h>
#endif
#endif

#include "runtime/conversation/conversation.h"
#include "runtime/engine/engine_factory.h"
#include "runtime/engine/engine_settings.h"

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
  h ^= std::hash<int>{}(static_cast<int>(k.accelerator)) + 0x9e3779b9 + (h << 6) + (h >> 2);
  h ^= std::hash<bool>{}(k.enableVision) + 0x9e3779b9 + (h << 6) + (h >> 2);
  h ^= std::hash<bool>{}(k.enableAudio) + 0x9e3779b9 + (h << 6) + (h >> 2);
  h ^= std::hash<int>{}(static_cast<int>(k.visionAccelerator)) + 0x9e3779b9 + (h << 6) + (h >> 2);
  h ^= std::hash<int>{}(static_cast<int>(k.audioAccelerator)) + 0x9e3779b9 + (h << 6) + (h >> 2);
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
    ::litert::lm::Backend audio_backend) {
  auto assets = ::litert::lm::ModelAssets::Create(model_path);
  if (!assets.ok()) return assets.status();

  std::optional<::litert::lm::Backend> vision_opt =
      enable_vision ? std::optional<::litert::lm::Backend>{vision_backend} : std::nullopt;
  std::optional<::litert::lm::Backend> audio_opt =
      enable_audio ? std::optional<::litert::lm::Backend>{audio_backend} : std::nullopt;

  return ::litert::lm::EngineSettings::CreateDefault(
      std::move(*assets), text_backend, vision_opt, audio_opt);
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
static const char kProbeImageBase64[] =
    "/9j/4AAQSkZJRgABAQEASABIAAD/2wBDAAgGBgcGBQgHBwcJCQgKDBQNDAsLDB"
    "kSEw8UHRofHh0aHBwgJC4nICIsIxwcKDcpLDAxNDQ0Hyc5PTgyPC4zNDL/2wBD"
    "AQkJCQwLDBgNDRgyIRwhMjIyMjIyMjIyMjIyMjIyMjIyMjIyMjIyMjIyMjIyMj"
    "IyMjIyMjIyMjIyMjIyMjL/wAARCAABAAEDASIAAhEBAxEB/8QAFgABAQEAAAAA"
    "AAAAAAAAAAAAAAcH/xAAUEAEAAAAAAAAAAAAAAAAAAAAA/8QAFAEBAAAAAAAAAA"
    "AAAAAAAAAAP/8QAFBEBAAAAAAAAAAAAAAAAAAAAAP/aAAwDAQACEQMRAD8AKwAB/9k=";

// Inner probe: runs inline in the calling process. On Android/Linux this is
// wrapped by probeVisionExecutor() (below) which isolates it in a subprocess.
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

// Safe probe wrapper.
//
// On Android/Linux, runs probeVisionExecutorInner in a forked subprocess so a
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
// On macOS/iOS (Metal) and non-POSIX platforms the probe runs inline — GPU
// driver crashes at inference time are not expected there.
//
// CPU vision executors are NOT probed here: CPU failures are caught at
// EngineFactory::CreateDefault time; Fail-mode-B only occurs with GPU executors.
static absl::Status probeVisionExecutor(::litert::lm::Engine& engine) {
#if defined(__linux__)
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
#else
  // macOS/iOS and other non-Linux POSIX: inline probe.
  return probeVisionExecutorInner(engine);
#endif  // defined(__linux__)
}

// ─── Default EngineCreator (3-tier fallback with Fail-mode-B probe) ──────────

static absl::StatusOr<EngineCreationResult> defaultCreator(const EngineConfig& cfg) {
  const ::litert::lm::Backend text_primary = toBackend(cfg.accelerator);
  const ::litert::lm::Backend text_cpu = ::litert::lm::Backend::CPU;
  const ::litert::lm::Backend vision_requested = toBackend(cfg.visionAccelerator);
  // Audio executor always runs on CPU — there is no GPU audio path in LiteRT-LM.
  // Warn and override if a non-CPU accelerator is requested for audio.
  if (cfg.enableAudio &&
      cfg.audioAccelerator !=
          com::cortexswarm::cortexkernel::ai::litertlm::LiteRtLmAccelerator::CPU) {
    ABSL_LOG(WARNING)
        << "[CortexKernel] audioAccelerator is not CPU, but the LiteRT-LM audio executor "
        << "always runs on CPU. Overriding to CPU. Update LiteRtLmSettings.audioAccelerator "
        << "to suppress this warning.";
  }
  // Always CPU for audio — ignore audioAccelerator regardless of what was set.
  const ::litert::lm::Backend audio_effective = ::litert::lm::Backend::CPU;

  // Attempt engine construction with text-backend CPU fallback (allowFallback).
  auto tryCreate = [&](bool vision, ::litert::lm::Backend vb,
                       bool audio, ::litert::lm::Backend ab)
      -> absl::StatusOr<std::unique_ptr<::litert::lm::Engine>> {
    auto attempt = [&](::litert::lm::Backend text_backend)
        -> absl::StatusOr<std::unique_ptr<::litert::lm::Engine>> {
      auto settings = buildEngineSettings(
          cfg.modelPath, text_backend, vision, vb, audio, ab);
      if (!settings.ok()) return settings.status();
      return ::litert::lm::EngineFactory::CreateDefault(std::move(*settings));
    };

    auto result = attempt(text_primary);
    if (result.ok()) return result;

    absl::Status primary_err = result.status();
    if (cfg.allowFallback && text_primary != text_cpu) {
      auto fallback = attempt(text_cpu);
      if (fallback.ok()) {
        ABSL_LOG(WARNING) << "[CortexKernel] Primary text backend failed ("
                          << primary_err.message()
                          << "); allowFallback=true, retrying with CPU.";
        return fallback;
      }
      return absl::Status(
          primary_err.code(),
          std::string(primary_err.message()) +
              " | CPU fallback also failed: " +
              std::string(fallback.status().message()));
    }
    return primary_err;
  };

  // ── Tier 1: exactly as configured ──────────────────────────────────────────
  absl::Status last_err;
  bool probeActuallyRan = false;
  do {
    auto engine = tryCreate(
        cfg.enableVision, vision_requested, cfg.enableAudio, audio_effective);
    if (!engine.ok()) {
      last_err = engine.status();
      ABSL_LOG(WARNING) << "[CortexKernel] Tier 1 (requested backends) failed: "
                        << last_err.message();
      break;
    }
    // Probe for Fail-mode-B: GPU executor initialises but breaks at inference.
    // Skip when vision uses CPU — CPU failures are caught at CreateDefault time.
    const bool visionUsesGpu = (vision_requested != text_cpu);
    if (cfg.enableVision && cfg.probeMultimodalOnInit && visionUsesGpu) {
      probeActuallyRan = true;
      auto probe = probeVisionExecutor(**engine);
      if (!probe.ok()) {
        last_err = probe;
        ABSL_LOG(WARNING)
            << "[CortexKernel] Tier 1 vision probe failed ("
            << probe.message()
            << "). GPU may be unavailable at inference time (e.g. Pixel 8 Pro "
            << "/ Tensor G3 without OpenCL). Attempting Tier 2 (CPU modalities).";
        break;
      }
    }
    ABSL_LOG(INFO) << "[CortexKernel] Engine created with requested backends (Tier 1).";
    return EngineCreationResult{std::move(*engine), EngineCreationTier::REQUESTED,
                                cfg.enableVision, cfg.enableAudio, probeActuallyRan};
  } while (false);

  // Stop here if no vision/audio was requested or modality fallback is disabled.
  if (!(cfg.enableVision || cfg.enableAudio) || !cfg.allowModalityFallback) {
    return last_err;
  }

  // Concurrency note: concurrent requests for the SAME key are properly
  // serialised — the second caller sees the LOADING entry and waits on
  // loadFuture, which resolves once defaultCreator finishes all tiers.
  // Requests for semantically equivalent but DIFFERENT keys (e.g. GPU key vs
  // CPU key that both end up at Tier 2) produce separate pool entries and
  // separate engine instances. This is acceptable: pool eviction keeps at most
  // maxLoadedModels engines resident.

  // ── Tier 2: same modalities, CPU for vision/audio backends ─────────────────
  // CPU vision executors are not probed: CPU failures are caught at
  // EngineFactory::CreateDefault time (no Fail-mode-B for CPU).
  do {
    auto engine2 = tryCreate(cfg.enableVision, text_cpu, cfg.enableAudio, text_cpu);
    if (!engine2.ok()) {
      ABSL_LOG(WARNING) << "[CortexKernel] Tier 2 (CPU modalities) failed: "
                        << engine2.status().message();
      last_err = engine2.status();
      break;
    }
    ABSL_LOG(WARNING)
        << "[CortexKernel] Tier 1 failed. Using CPU backends for modalities (Tier 2). "
        << "Vision/audio performance may be reduced.";
    return EngineCreationResult{std::move(*engine2), EngineCreationTier::CPU_MODALITIES,
                                cfg.enableVision, cfg.enableAudio};
  } while (false);

  // ── Tier 3: text only ──────────────────────────────────────────────────────
  auto engine3 = tryCreate(false, text_cpu, false, text_cpu);
  if (engine3.ok()) {
    ABSL_LOG(WARNING)
        << "[CortexKernel] Multimodal backends unavailable. Running in text-only mode "
        << "(Tier 3). Image and audio content will be rejected at inference time. "
        << "Check device GPU/OpenCL support.";
    return EngineCreationResult{std::move(*engine3), EngineCreationTier::TEXT_ONLY,
                                false, false};
  }
  ABSL_LOG(ERROR)
      << "[CortexKernel] Tier 3 (text-only) also failed: "
      << engine3.status().message()
      << " — model file may be corrupt or incompatible.";

  return last_err;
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
                                    cfg.enableVision, cfg.enableAudio};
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
  litert_lm_set_min_log_level(2);  // ERROR — suppress INFO/WARNING by default
  return JNI_VERSION_1_6;
}
#else
__attribute__((constructor)) static void CortexKernelInitLiteRtLmLogLevel() {
  litert_lm_set_min_log_level(2);  // ERROR — suppress INFO/WARNING by default
}
#endif
#endif  // CK_LITERTLM_SHARED

#endif  // CK_WITH_LITERTLM
