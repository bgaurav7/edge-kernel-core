#include "LiteRtLmEnginePool.h"

#include <cortexkernel/core/ai/ErrorMessages.h>
#include <cortexkernel/core/ai/JsonKeys.h>
#include "LiteRtLmWire.h"

#ifdef CK_WITH_LITERTLM
#include "LiteRtLmBackendResolver.h"
#include "LiteRtLmProbeImage.h"
#include "ai/runtime/kv/TokenBudgetEstimator.h"
#include "ai/runtime/host/RuntimeHost.h"
#include "ai/runtime/events/RuntimeEventBus.h"
#include "ai/runtime/telemetry/RuntimeEventSources.h"
#include "ai/runtime/governance/RuntimeMemoryReporter.h"
#include "LiteRtLmUtils.h"

namespace runtime = ::cortexkernel::ai::runtime;

#ifdef CK_LITERTLM_SHARED
#include "runtime/util/logging.h"
#if defined(__ANDROID__)
#include <jni.h>
#endif
#endif

#include <cassert>
#include <cerrno>
#include <cstring>
#include <mutex>
#include <nlohmann/json.hpp>
#include <optional>
#include <stdexcept>
#include <thread>

#include "absl/log/log.h"
#include "runtime/conversation/conversation.h"
#include "runtime/engine/engine_factory.h"
#include "runtime/engine/engine_settings.h"
#include "runtime/executor/llm_executor_settings.h"

#if defined(__unix__) || defined(__APPLE__)
#include <sys/stat.h>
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
#include <fcntl.h>
#include <mach-o/loader.h>
#endif
#if defined(__APPLE__) && !(defined(TARGET_OS_OSX) && TARGET_OS_OSX)
#include <setjmp.h>
#include <signal.h>
#endif
#if defined(_WIN32)
#include <excpt.h>

namespace runtime = ::cortexkernel::ai::runtime;
#endif

namespace cortexkernel::litertlm {

namespace ai = ::cortexkernel::core::ai;
// ─── normalizeAccelerator
// ───────────────────────────────────────────────────── Maps AUTO →
// platform-best backend; reads GpuHealthState poison flags to substitute CPU
// for GPU/NPU where accelerators are known-bad (iOS SIGSEGV, macOS dylib arch,
// Android emulator / WebGPU sampler incompatibility). Fix 5: pure read — no
// side effects.  The macOS arch check is triggered once by
// GpuHealthState::ensureMacosArchCheckRan(), called from the pool constructor.
static ai::AiAccelerator normalizeAccelerator(ai::AiAccelerator accel,
                                              const GpuHealthState& health) {
  using Accel = ai::AiAccelerator;
  if (health.isGpuPoisoned()) {
    if (accel == Accel::GPU || accel == Accel::AUTO) return Accel::CPU;
#if defined(__ANDROID__)
    if (accel == Accel::NPU) return Accel::CPU;
#endif
    return accel;
  }
  if (accel != Accel::AUTO) return accel;
#if defined(__ANDROID__)
  return Accel::NPU;
#else
  return Accel::GPU;
#endif
}

// ─── LiteRtLmEngineKey ────────────────────────────────────────────────────────

bool LiteRtLmEngineKey::operator==(const LiteRtLmEngineKey& o) const noexcept {
  return modelPath == o.modelPath && accelerator == o.accelerator &&
         enableVision == o.enableVision && enableAudio == o.enableAudio &&
         visionAccelerator == o.visionAccelerator &&
         audioAccelerator == o.audioAccelerator;
}

LiteRtLmEngineKey LiteRtLmEngineKey::fromConfig(const EngineConfig& config) {
  return fromConfig(config, processGpuHealthState());
}

LiteRtLmEngineKey LiteRtLmEngineKey::fromConfig(const EngineConfig& config,
                                                const GpuHealthState& health) {
  using Accel = ai::AiAccelerator;

  // Fix 10: audio always runs on CPU — normalize non-CPU audioAccelerator to
  // CPU so pool key matches the engine that will actually be built.
  Accel effectiveAudioAccel = config.audioAccelerator;
  if (config.enableAudio && effectiveAudioAccel != Accel::CPU) {
    effectiveAudioAccel = Accel::CPU;
  }

  // Vision: substitute CPU if GPU is poisoned.
  Accel effectiveVisionAccel = config.visionAccelerator;
  if (health.isGpuPoisoned() && effectiveVisionAccel == Accel::GPU) {
    effectiveVisionAccel = Accel::CPU;
  }

  return {
      config.modelPath,     normalizeAccelerator(config.accelerator, health),
      config.enableVision,  config.enableAudio,
      effectiveVisionAccel, effectiveAudioAccel};
}

std::size_t LiteRtLmEngineKeyHash::operator()(
    const LiteRtLmEngineKey& k) const noexcept {
  std::size_t h = std::hash<std::string>{}(k.modelPath);
  mixHash(h, std::hash<int>{}(static_cast<int>(k.accelerator)));
  mixHash(h, std::hash<bool>{}(k.enableVision));
  mixHash(h, std::hash<bool>{}(k.enableAudio));
  mixHash(h, std::hash<int>{}(static_cast<int>(k.visionAccelerator)));
  mixHash(h, std::hash<int>{}(static_cast<int>(k.audioAccelerator)));
  return h;
}

// ─── macOS GPU dylib arch pre-check ──────────────────────────────────────────
// Fix 9: Read the Mach-O header from disk without loading the dylib.
// Previous approach used dlopen (even with RTLD_NOLOAD + fallback to
// RTLD_LAZY), which could run dylib init constructors on the arch-mismatch
// fallback path. Strategy: locate the dylib via dladdr (framework directory of
// this .so), then open the file, read sizeof(mach_header_64) bytes, and check
// cputype.
#if defined(__APPLE__) && defined(TARGET_OS_OSX) && TARGET_OS_OSX
static absl::Status preCheckGpuDylibArch() {
  static const char* kCandidates[] = {"libLiteRtMetalAccelerator.dylib",
                                      "libLiteRtWebGpuAccelerator.dylib"};

  // Find the directory of this shared library / framework via dladdr.
  // The GPU dylib is expected to be in the same directory.
  Dl_info selfInfo = {};
  std::string frameworkDir;
  if (::dladdr(reinterpret_cast<void*>(&preCheckGpuDylibArch), &selfInfo) &&
      selfInfo.dli_fname) {
    std::string path(selfInfo.dli_fname);
    auto slash = path.rfind('/');
    if (slash != std::string::npos) frameworkDir = path.substr(0, slash + 1);
  }

  for (const char* name : kCandidates) {
    // Prefer the framework-relative path; fall back to bare name for dlopen
    // search.
    std::string candidate = frameworkDir.empty() ? name : (frameworkDir + name);

    int fd = ::open(candidate.c_str(), O_RDONLY);
    if (fd < 0 && !frameworkDir.empty()) {
      // Not found relative to framework dir — try bare name via PATH/RPATH.
      // We intentionally do NOT load it (no dlopen); if it can't be found by
      // path, EngineFactory will fail cleanly when it tries to load it.
      continue;
    }
    if (fd < 0) continue;

    struct mach_header_64 hdr = {};
    ssize_t n = ::read(fd, &hdr, sizeof(hdr));
    ::close(fd);

    if (n < static_cast<ssize_t>(sizeof(hdr))) continue;

#if defined(__arm64__)
    constexpr cpu_type_t kExpected = CPU_TYPE_ARM64;
    const char* kExpectedName = "arm64";
#elif defined(__x86_64__)
    constexpr cpu_type_t kExpected = CPU_TYPE_X86_64;
    const char* kExpectedName = "x86_64";
#else
    (void)candidate;
    break;
#endif
    if (hdr.magic != MH_MAGIC_64 && hdr.magic != MH_CIGAM_64) continue;
    if (hdr.cputype != kExpected) {
      return absl::InternalError(
          std::string("GPU dylib arch mismatch: '") + candidate + "' cputype=" +
          std::to_string(hdr.cputype) + " expected=" + kExpectedName +
          ". Download the correct prebuilt zip for this machine architecture.");
    }
    return absl::OkStatus();  // Found and verified.
  }
  return absl::OkStatus();  // Not found — EngineFactory will fail cleanly if needed.
}
#endif

// Fix 5: Run the macOS arch check exactly once per process, updating the
// health state's macosArchPoisoned flag.  Subsequent calls are no-ops.
// Called from the LiteRtLmEnginePool constructor so the check runs before any
// key derivation or engine creation on that pool.
static void ensureMacosArchCheckRan(GpuHealthState& health) {
#if defined(__APPLE__) && defined(TARGET_OS_OSX) && TARGET_OS_OSX
  static std::once_flag sOnce;
  std::call_once(sOnce, [&health] {
    auto s = preCheckGpuDylibArch();
    if (!s.ok()) {
      health.macosArchPoisoned.store(true, std::memory_order_release);
      ABSL_LOG(WARNING) << "[CortexKernel] " << s.message()
                        << " GPU vision permanently disabled for this process.";
    }
  });
#else
  (void)health;
#endif
}

// ─── ModelCapabilities cache ──────────────────────────────────────────────────
// Fix 11: Cache detectModelCapabilities results by (path, mtime) so the
// 4-pass model file scan runs at most once per model version per process.
namespace {
struct CapsCacheKey {
  std::string path;
  time_t mtime = 0;
  bool operator==(const CapsCacheKey& o) const noexcept {
    return path == o.path && mtime == o.mtime;
  }
};
struct CapsCacheKeyHash {
  std::size_t operator()(const CapsCacheKey& k) const noexcept {
    std::size_t h = std::hash<std::string>{}(k.path);
    mixHash(h, std::hash<time_t>{}(k.mtime));
    return h;
  }
};
}  // namespace

static ModelCapabilities detectModelCapabilitiesCached(
    const std::string& path) {
  static std::mutex sMutex;
  static std::unordered_map<CapsCacheKey, ModelCapabilities, CapsCacheKeyHash>
      sCache;

  struct stat st{};
  time_t mtime = (::stat(path.c_str(), &st) == 0) ? st.st_mtime : 0;
  CapsCacheKey key{path, mtime};

  {
    std::lock_guard<std::mutex> lk(sMutex);
    auto it = sCache.find(key);
    if (it != sCache.end()) return it->second;
  }

  ModelCapabilities caps = detectModelCapabilities(path);

  {
    std::lock_guard<std::mutex> lk(sMutex);
    sCache[key] = caps;
  }
  return caps;
}

// ─── Engine creation helpers ─────────────────────────────────────────────────

static absl::StatusOr<::litert::lm::EngineSettings> buildEngineSettings(
    const std::string& model_path, ::litert::lm::Backend text_backend,
    bool enable_vision, ::litert::lm::Backend vision_backend, bool enable_audio,
    ::litert::lm::Backend audio_backend,
    bool enable_speculative_decoding = false) {
  auto assets = ::litert::lm::ModelAssets::Create(model_path);
  if (!assets.ok()) return assets.status();

  std::optional<::litert::lm::Backend> vision_opt =
      enable_vision ? std::optional<::litert::lm::Backend>{vision_backend}
                    : std::nullopt;
  std::optional<::litert::lm::Backend> audio_opt =
      enable_audio ? std::optional<::litert::lm::Backend>{audio_backend}
                   : std::nullopt;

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
// Fail-mode-B: Engine::CreateEngine returns ok but inference silently fails.
// The probe creates a temporary Conversation, sends a 1×1 JPEG, and checks
// whether the vision executor returns a valid response.

static absl::Status probeVisionExecutorInner(::litert::lm::Engine& engine,
                                             const std::string& imageBase64) {
  ::litert::lm::SessionConfig sc = ::litert::lm::SessionConfig::CreateDefault();
  sc.SetVisionModalityEnabled(true);

  auto conv_config =
      ::litert::lm::ConversationConfig::Builder().SetSessionConfig(sc).Build(
          engine);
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
  probe_msg[ai::JsonKeys::ROLE] = kWireRoleUser;
  probe_msg[ai::JsonKeys::CONTENT] = nlohmann::ordered_json::array();
  probe_msg[ai::JsonKeys::CONTENT].push_back(
      {{ai::JsonKeys::TYPE, ai::JsonKeys::TEXT}, {ai::JsonKeys::TEXT, "x"}});
  probe_msg[ai::JsonKeys::CONTENT].push_back(
      {{ai::JsonKeys::TYPE, ai::JsonKeys::TYPE_VALUE_IMAGE},
       {ai::JsonKeys::BLOB, imageBase64}});

  auto result = (*conv)->SendMessage(probe_msg);
  if (!result.ok()) {
    return absl::InternalError(std::string("vision probe: inference failed: ") +
                               std::string(result.status().message()));
  }

  return absl::OkStatus();
}

static absl::Status probeAudioExecutor(::litert::lm::Engine& engine) {
  ::litert::lm::SessionConfig sc = ::litert::lm::SessionConfig::CreateDefault();
  sc.SetAudioModalityEnabled(true);
  auto conv_config =
      ::litert::lm::ConversationConfig::Builder().SetSessionConfig(sc).Build(
          engine);
  if (!conv_config.ok()) {
    return absl::InternalError(
        std::string("audio probe: ConversationConfig build failed: ") +
        std::string(conv_config.status().message()));
  }
  return absl::OkStatus();
}

// ─── iOS probe signal handler ─────────────────────────────────────────────────
// Fix 3: serialise concurrent iOS probes with a process-wide mutex.
// sigaction is process-wide: two concurrent calls would clobber each other's
// sa_old_* restores and sigjmp_buf states.
#if defined(__APPLE__) && !(defined(TARGET_OS_OSX) && TARGET_OS_OSX)
static absl::Status probeVisionExecutorIOS(::litert::lm::Engine& engine,
                                           GpuHealthState& health,
                                           const std::string& imageBase64) {
  if (health.iosPoisoned.load(std::memory_order_acquire)) {
    return absl::InternalError(
        "GPU permanently disabled: prior SIGSEGV/SIGBUS recovery left Metal "
        "state dirty. Restart the app to re-enable GPU.");
  }

  static std::mutex g_iosProbeMutex;  // Fix 3: serialise concurrent iOS probes
  std::lock_guard<std::mutex> probeLock(g_iosProbeMutex);

  thread_local sigjmp_buf jmpbuf;
  struct sigaction sa_new{};
  struct sigaction sa_old_segv{};
  struct sigaction sa_old_bus{};

  sa_new.sa_handler = [](int) { siglongjmp(jmpbuf, 1); };
  sigemptyset(&sa_new.sa_mask);
  sa_new.sa_flags = 0;

  ::sigaction(SIGSEGV, &sa_new, &sa_old_segv);
  ::sigaction(SIGBUS, &sa_new, &sa_old_bus);

  absl::Status result;
  if (sigsetjmp(jmpbuf, 1) == 0) {
    result = probeVisionExecutorInner(engine, imageBase64);
  } else {
    health.iosPoisoned.store(true, std::memory_order_release);
    result = absl::InternalError(
        "vision probe: GPU driver crashed (SIGSEGV/SIGBUS on iOS). "
        "GPU permanently disabled for this process lifetime. "
        "Verify Metal dylib arch: file libLiteRtMetalAccelerator.dylib must "
        "show arm64.");
  }

  ::sigaction(SIGSEGV, &sa_old_segv, nullptr);
  ::sigaction(SIGBUS, &sa_old_bus, nullptr);
  return result;
}
#endif

// Platform-isolated vision probe wrapper.
static absl::Status probeVisionExecutor(::litert::lm::Engine& engine,
                                        GpuHealthState& health,
                                        const std::string& imageBase64) {
#if defined(__APPLE__) && !(defined(TARGET_OS_OSX) && TARGET_OS_OSX)
  return probeVisionExecutorIOS(engine, health, imageBase64);
#elif defined(__APPLE__) && defined(TARGET_OS_OSX) && TARGET_OS_OSX
  // macOS: inline — arch pre-check already ran in pool constructor.
  return probeVisionExecutorInner(engine, imageBase64);
#elif defined(__linux__)
  // Fix 2 note: the forked child reuses the parent's in-memory Engine.
  // GPU driver state is typically copy-on-write safe for a probe-only child,
  // but for robustness a future improvement would create the Engine in the
  // child.
  pid_t pid = ::fork();
  if (pid < 0) {
    ABSL_LOG(WARNING) << "[CortexKernel] vision probe: fork() failed ("
                      << ::strerror(errno)
                      << "); running probe inline — GPU driver SIGSEGV here "
                         "kills the process.";
    return probeVisionExecutorInner(engine, imageBase64);
  }
  if (pid == 0) {
    ::prctl(PR_SET_DUMPABLE, 0);
    ::prctl(PR_SET_PDEATHSIG, SIGKILL);
    auto s = probeVisionExecutorInner(engine, imageBase64);
    ::_exit(s.ok() ? 0 : 1);
  }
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
            ") — GPU vision unavailable on this device.");
      }
      return (WIFEXITED(wstatus) && WEXITSTATUS(wstatus) == 0)
                 ? absl::OkStatus()
                 : absl::InternalError(
                       "vision probe: inference failed in subprocess.");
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
      << kTimeoutMs << " ms — GPU driver may be deadlocked.";
  ::kill(pid, SIGKILL);
  ::waitpid(pid, nullptr, 0);
  return absl::InternalError("vision probe: timed out.");
#elif defined(_WIN32)
  __try {
    return probeVisionExecutorInner(engine, imageBase64);
  } __except (EXCEPTION_EXECUTE_HANDLER) {
    return absl::InternalError(
        "vision probe: GPU executor raised a structured exception (SEH).");
  }
#else
  return probeVisionExecutorInner(engine, imageBase64);
#endif
}

// ─── Tier attempt helpers — Fix 12 ───────────────────────────────────────────
// defaultCreator is decomposed into three attempt functions to improve
// readability and testability. Each returns nullopt on failure (proceed to
// next tier), or a filled EngineCreationResult on success.

// tryCreate: iterate the text-backend chain from startFrom, building an engine
// with the given vision/audio backends.  Writes the successful backend to
// *lastSuccessfulOut if non-null.  Fix 14: explicit out-param instead of
// capturing by reference, preventing fragility if lambda ever becomes async.
static absl::StatusOr<std::unique_ptr<::litert::lm::Engine>> tryCreateEngine(
    const EngineConfig& cfg, const ModelCapabilities& caps,
    const std::vector<::litert::lm::Backend>& textChain,
    std::optional<::litert::lm::Backend> vision_opt,
    std::optional<::litert::lm::Backend> audio_opt,
    std::optional<::litert::lm::Backend> startFrom,
    std::optional<::litert::lm::Backend>* lastSuccessfulOut) {
  using Backend = ::litert::lm::Backend;
  if (textChain.empty()) return absl::InternalError("backend chain is empty");

  std::size_t startIdx = 0;
  if (startFrom.has_value()) {
    for (std::size_t i = 0; i < textChain.size(); ++i) {
      if (textChain[i] == *startFrom) {
        startIdx = i;
        break;
      }
    }
  }

  absl::Status last;
  for (std::size_t i = startIdx; i < textChain.size(); ++i) {
    const Backend tb = textChain[i];
    auto settings = buildEngineSettings(
        cfg.modelPath, tb, vision_opt.has_value(),
        vision_opt.value_or(Backend::CPU), audio_opt.has_value(),
        audio_opt.value_or(Backend::CPU),
        cfg.enableSpeculativeDecoding && caps.hasMtpDrafter);
    if (!settings.ok()) {
      last = settings.status();
      continue;
    }
    auto eng = ::litert::lm::EngineFactory::CreateDefault(std::move(*settings));
    if (eng.ok()) {
      if (lastSuccessfulOut) *lastSuccessfulOut = tb;
      return eng;
    }
    last = eng.status();
    if (!cfg.allowFallback) break;
  }
  return last;
}

// Fix 12: Tier 1 attempt — requested modalities + requested backends.
static std::optional<EngineCreationResult> attemptTier1(
    const EngineConfig& cfg, const ModelCapabilities& caps,
    const ResolvedBackends& resolved, GpuHealthState& health,
    std::optional<::litert::lm::Backend>* lastSuccessfulOut) {
  using Backend = ::litert::lm::Backend;

  auto eng =
      tryCreateEngine(cfg, caps, resolved.textChain, resolved.visionBackend,
                      resolved.audioBackend, std::nullopt, lastSuccessfulOut);
  if (!eng.ok()) {
    ABSL_LOG(WARNING)
        << "[CortexKernel] Engine creation with requested modality backends "
        << "failed: " << eng.status().message();
    return std::nullopt;
  }

  ModalitiesProbed probed;
  const std::string& probeImg = cfg.probeImageBase64.empty()
                                    ? kDefaultProbeImageBase64
                                    : cfg.probeImageBase64;  // Fix 18

  const bool visionUsesGpu = resolved.visionBackend.has_value() &&
                             resolved.visionBackend.value() != Backend::CPU;
  // On iOS device builds, probeMultimodalOnInit cannot suppress the vision
  // probe. The signal-isolated probe (sigsetjmp+SIGSEGV handler) is the ONLY
  // safety net for wrong-arch Metal dylibs on iOS device — the Mach-O disk read
  // that runs at pool construction on macOS does NOT run on iOS (no separate
  // dylib on disk; the accelerator is embedded in the app bundle and arch
  // mismatches surface only at first GPU inference). Suppressing the probe
  // leaves the first real inference as an unprotected probe: SIGSEGV has no
  // handler → process killed → iosPoisoned never written → restart → repeat
  // (persistent crash loop). iOS Simulator and Mac Catalyst run on macOS
  // hardware; the macOS arch check at pool construction covers them, so they
  // may respect the flag.
#if defined(__APPLE__) && TARGET_OS_IOS && !TARGET_OS_MACCATALYST && \
    !TARGET_OS_SIMULATOR
  const bool shouldProbeVision = visionUsesGpu;
#else
  const bool shouldProbeVision = visionUsesGpu && cfg.probeMultimodalOnInit;
#endif
  if (shouldProbeVision) {
    probed.vision = ProbeResult::kPassed;  // assume pass; update on failure
    auto probe = probeVisionExecutor(**eng, health, probeImg);
    if (!probe.ok()) {
      probed.vision = ProbeResult::kFailed;
      ABSL_LOG(WARNING) << "[CortexKernel] Vision probe failed ("
                        << probe.message() << "). Falling back to CPU vision.";
      return std::nullopt;  // fall through to Tier 2
    }
  }

  // Audio probe: stays at Tier 1 regardless of outcome (audio never triggers
  // Tier 2/3). Asymmetry with vision probe:
  //   Vision GPU fail → SIGSEGV / driver crash → engine may be in corrupt state
  //   →
  //     must recreate with CPU vision (Tier 2) to get a clean engine.
  //   Audio fail → clean absl::Status from ConversationConfig::Build (no GPU,
  //     no driver crash, no corrupt state) → audio simply disabled in this
  //     engine, no reason to recreate. Audio is always CPU-backed; Tier 2 uses
  //     the same CPU audio path and would hit the identical config error.
  auto mutableResolved = resolved;
  if (mutableResolved.audioBackend.has_value() && cfg.probeMultimodalOnInit) {
    probed.audio = ProbeResult::kPassed;
    auto audio_probe = probeAudioExecutor(**eng);
    if (!audio_probe.ok()) {
      probed.audio = ProbeResult::kFailed;
      ABSL_LOG(WARNING) << "[CortexKernel] Audio probe failed: "
                        << audio_probe.message()
                        << " — audio will be unavailable.";
      mutableResolved.audioBackend = std::nullopt;
    }
  }

  ABSL_LOG(INFO)
      << "[CortexKernel] Engine created at Tier 1 (requested backends).";
  return EngineCreationResult{
      std::move(*eng),
      EngineRuntimeFacts{EngineCreationTier::REQUESTED,
                         mutableResolved.visionBackend.has_value(),
                         mutableResolved.audioBackend.has_value(), probed, caps,
                         mutableResolved.visionBackend.value_or(Backend::CPU),
                         /*visionDegraded=*/false}};
}

// Fix 12: Tier 2 attempt — CPU vision, reuse known-good text backend.
static std::optional<EngineCreationResult> attemptTier2(
    const EngineConfig& cfg, const ModelCapabilities& caps,
    const ResolvedBackends& resolved, const ModalitiesProbed& tier1Probed,
    std::optional<::litert::lm::Backend>* lastSuccessfulOut) {
  using Backend = ::litert::lm::Backend;
  if (!resolved.visionBackend.has_value()) return std::nullopt;

  auto eng = tryCreateEngine(
      cfg, caps, resolved.textChain, std::optional<Backend>{Backend::CPU},
      resolved.audioBackend, *lastSuccessfulOut, lastSuccessfulOut);
  if (!eng.ok()) {
    ABSL_LOG(WARNING) << "[CortexKernel] CPU vision also failed: "
                      << eng.status().message();
    return std::nullopt;
  }

  ABSL_LOG(WARNING)
      << "[CortexKernel] GPU vision unavailable; using CPU vision (Tier 2). "
      << "Vision inference may be significantly slower.";
  return EngineCreationResult{
      std::move(*eng),
      EngineRuntimeFacts{EngineCreationTier::CPU_MODALITIES, true,
                         resolved.audioBackend.has_value(), tier1Probed, caps,
                         Backend::CPU, /*visionDegraded=*/true}};
}

// Fix 12: Tier 3 attempt — text only, reuse known-good text backend.
static std::optional<EngineCreationResult> attemptTier3(
    const EngineConfig& cfg, const ModelCapabilities& caps,
    const ResolvedBackends& resolved, const ModalitiesProbed& tier1Probed,
    std::optional<::litert::lm::Backend>* lastSuccessfulOut) {
  using Backend = ::litert::lm::Backend;

  auto eng =
      tryCreateEngine(cfg, caps, resolved.textChain, std::nullopt, std::nullopt,
                      *lastSuccessfulOut, lastSuccessfulOut);
  if (!eng.ok()) {
    ABSL_LOG(ERROR) << "[CortexKernel] Tier 3 (text-only) failed: "
                    << eng.status().message() << " — "
                    << ai::ErrorMessages::MODEL_FILE_CORRUPT_OR_INCOMPATIBLE;
    return std::nullopt;
  }

  ABSL_LOG(WARNING) << "[CortexKernel] All modality backends failed; running "
                       "text-only (Tier 3).";
  return EngineCreationResult{
      std::move(*eng),
      EngineRuntimeFacts{EngineCreationTier::TEXT_ONLY, false, false,
                         tier1Probed, caps, Backend::CPU,
                         /*visionDegraded=*/false}};
}

// ─── defaultCreator ───────────────────────────────────────────────────────────
//
// Design:
//   1. Detect model capabilities (cached by path+mtime).
//   2. Apply platform poison downgrades to effectiveCfg so resolveBackends()
//      builds a chain consistent with normalizeAccelerator() and fromConfig().
//   3. Attempt Tier 1 → Tier 2 → Tier 3 via the extracted attempt functions.
//
// Concurrency: concurrent requests for the SAME key are serialised — the
// second caller sees LOADING and waits on loadFuture.

static absl::StatusOr<EngineCreationResult> defaultCreator(
    const EngineConfig& cfg, GpuHealthState& health) {
  using Accel = ai::AiAccelerator;

  // Step 1: Detect capabilities.
  // Model capabilities gate executor loading at resolve time (resolveBackends):
  //   caps.hasVision=false OR enableVision=false → visionBackend=nullopt → no
  //   vision executor
  //     loaded, no probe run, no Tier 2 attempted — visionAvailable=false.
  //   caps.hasNpuSections=false → NPU backend skipped in text chain
  //   immediately,
  //     no EngineFactory call wasted on a known-absent compiled section.
  //   caps.hasMtpDrafter=false → speculative decoding disabled even if
  //   enableSpeculativeDecoding=true.
  // Capability detection is fast (settings construction only, no GPU plugin, no
  // Engine load).
  const ModelCapabilities caps = detectModelCapabilitiesCached(cfg.modelPath);

  if (caps.contextWindowTokens == 0) {
    ABSL_LOG(ERROR)
        << "[CortexKernel] Model metadata field max_num_tokens is absent or "
           "zero. Token budget uses conservative estimates — KV cache "
           "overflow is possible with long conversations.";
  }
  if (cfg.enableAudio && caps.hasAudio && cfg.audioAccelerator != Accel::CPU)
    ABSL_LOG(WARNING) << "[CortexKernel] audioAccelerator is not CPU, but the "
                         "LiteRT-LM audio executor "
                      << "always runs on CPU. Overriding to CPU.";
  if (cfg.enableSpeculativeDecoding && !caps.hasMtpDrafter)
    ABSL_LOG(INFO) << "[CortexKernel] Speculative decoding disabled: model has "
                      "no drafter.";

  // Step 2: Apply platform poison downgrades, capability gating, and KV budget
  // derivation before resolveBackends.
  EngineConfig effectiveCfg = cfg;

  if (effectiveCfg.enableVision && !caps.hasVision) {
    ABSL_LOG(WARNING) << "[CortexKernel] enable_vision requested but model "
                         "has no vision subgraph — disabling automatically.";
    effectiveCfg.enableVision = false;
  }
  if (effectiveCfg.enableAudio && !caps.hasAudio) {
    ABSL_LOG(WARNING) << "[CortexKernel] enable_audio requested but model "
                         "has no audio subgraph — disabling automatically.";
    effectiveCfg.enableAudio = false;
  }
  if (caps.contextWindowTokens > 0 && effectiveCfg.maxHistoryTokens == 0) {
    effectiveCfg.maxHistoryTokens = std::max(
        1, caps.contextWindowTokens - runtime::TokenBudgetEstimator::kDecodeReserve);
    ABSL_LOG(INFO) << "[CortexKernel] Derived max_history_tokens="
                   << effectiveCfg.maxHistoryTokens
                   << " from model context window " << caps.contextWindowTokens;
  }

  if (health.isGpuPoisoned()) {
    if (effectiveCfg.accelerator == Accel::GPU ||
        effectiveCfg.accelerator == Accel::AUTO
#if defined(__ANDROID__)
        || effectiveCfg.accelerator == Accel::NPU
#endif
    ) {
      effectiveCfg.accelerator = Accel::CPU;
    }
    if (effectiveCfg.visionAccelerator == Accel::GPU) {
      effectiveCfg.visionAccelerator = Accel::CPU;
    }
#if defined(__ANDROID__)
    // AVD CPU + XNNPACK: INT4/INT2 MTP drafter and multimodal init often fail.
    // Force text-only, no speculative decoding (see Tier 3 mtp_drafter errors).
    if (health.androidGpuPoisoned.load(std::memory_order_acquire)) {
      effectiveCfg.enableSpeculativeDecoding = false;
      effectiveCfg.enableVision = false;
      effectiveCfg.enableAudio = false;
    }
#endif
  }
  ResolvedBackends resolved = resolveBackends(effectiveCfg, caps);

  // Step 3: Text-only fast path.
  if (!resolved.visionBackend.has_value() &&
      !resolved.audioBackend.has_value()) {
    std::optional<::litert::lm::Backend> lastSuccessful;
    auto eng =
        tryCreateEngine(effectiveCfg, caps, resolved.textChain, std::nullopt,
                        std::nullopt, std::nullopt, &lastSuccessful);
    if (!eng.ok()) return eng.status();
    ABSL_LOG(INFO) << "[CortexKernel] Text-only engine created.";
    return EngineCreationResult{
        std::move(*eng),
        EngineRuntimeFacts{EngineCreationTier::REQUESTED, false, false,
                           ModalitiesProbed{}, caps, ::litert::lm::Backend::CPU,
                           false}};
  }

  // Step 4: Multimodal — attempt three tiers.
  std::optional<::litert::lm::Backend> lastSuccessful;
  if (auto r =
          attemptTier1(effectiveCfg, caps, resolved, health, &lastSuccessful)) {
    return std::move(*r);
  }
  if (!effectiveCfg.allowModalityFallback) {
    return absl::InternalError(
        "Engine creation failed and allowModalityFallback=false");
  }
  if (auto r = attemptTier2(effectiveCfg, caps, resolved, ModalitiesProbed{},
                            &lastSuccessful)) {
    return std::move(*r);
  }
  if (auto r = attemptTier3(effectiveCfg, caps, resolved, ModalitiesProbed{},
                            &lastSuccessful)) {
    return std::move(*r);
  }
  return absl::InternalError(ai::ErrorMessages::MODEL_FILE_CORRUPT_OR_INCOMPATIBLE);
}

// ─── LiteRtLmEnginePool ────────────────────────────────────────────────────────

LiteRtLmEnginePool::LiteRtLmEnginePool(LiteRtLmEnginePoolConfig config,
                                       GpuHealthState* healthState)
    : config_(config),
      healthState_(healthState ? healthState : &processGpuHealthState()) {
#ifdef CK_LITERTLM_SHARED
  litert::lm::SetMinLogSeverity(litert::lm::LogSeverity::kError);
#endif
  // Fix 5: trigger the macOS arch check eagerly in the constructor so that
  // normalizeAccelerator() and fromConfig() are pure reads thereafter.
  ensureMacosArchCheckRan(*healthState_);
  ensureAndroidGpuEnvironmentCheckRan(*healthState_);
  creator_ =
      [this](const EngineConfig& cfg) -> absl::StatusOr<EngineCreationResult> {
    return defaultCreator(cfg, *healthState_);
  };
}

LiteRtLmEnginePool::LiteRtLmEnginePool(LiteRtLmEnginePoolConfig config,
                                       EngineCreator creator,
                                       GpuHealthState* healthState)
    : config_(config),
      healthState_(healthState ? healthState : &processGpuHealthState()) {
#ifdef CK_LITERTLM_SHARED
  litert::lm::SetMinLogSeverity(litert::lm::LogSeverity::kError);
#endif
  ensureMacosArchCheckRan(*healthState_);
  ensureAndroidGpuEnvironmentCheckRan(*healthState_);
  creator_ = std::move(creator);
}

LiteRtLmEnginePool::~LiteRtLmEnginePool() {
  // Fix 1: collect all pending load futures, wait for them, then join threads.
  // Threads access mutex_/entries_ only inside their lock scope, so after
  // future.wait() they have released all pool state and are safe to join.
  std::vector<std::shared_future<absl::Status>> pending;
  {
    std::lock_guard<std::mutex> lk(mutex_);
    for (auto& [k, e] : entries_) {
      if ((e->state == LiteRtLmEngineState::LOADING ||
           e->state == LiteRtLmEngineState::LOAD_COMPLETING) &&
          e->loadFuture.valid()) {
        pending.push_back(e->loadFuture);
      }
    }
  }
  for (auto& f : pending) f.wait();

  // Join all owned threads (they have already called set_value at this point).
  for (auto& t : loadingThreads_) {
    if (t.joinable()) t.join();
  }
}

int LiteRtLmEnginePool::activeEngineCountLocked() const {
  int count = 0;
  for (const auto& [k, e] : entries_) {
    switch (e->state) {
      case LiteRtLmEngineState::LOADING:
      case LiteRtLmEngineState::LOAD_COMPLETING:
      case LiteRtLmEngineState::LOADED:
      case LiteRtLmEngineState::IDLE:
        ++count;
        break;
      default:
        break;
    }
  }
  return count;
}

LiteRtLmEngineEntry* LiteRtLmEnginePool::findLruIdleEntryLocked() const {
  LiteRtLmEngineEntry* lru = nullptr;
  for (const auto& [k, e] : entries_) {
    // LOAD_COMPLETING has no active lease — eligible for LRU eviction.
    if (e->state == LiteRtLmEngineState::IDLE ||
        e->state == LiteRtLmEngineState::LOAD_COMPLETING) {
      if (!lru || e->lastUsed < lru->lastUsed) lru = e.get();
    }
  }
  return lru;
}

void LiteRtLmEnginePool::evictStalePoisonedKeysLocked(
    LiteRtLmEngineEntry* skip) {
  // Only meaningful on iOS device builds where iosPoisoned can be set.
  // On macOS/Android/Windows this is always a no-op (iosPoisoned never becomes
  // true).
#if defined(__APPLE__) && TARGET_OS_IOS && !TARGET_OS_MACCATALYST && \
    !TARGET_OS_SIMULATOR
  using Accel = ai::AiAccelerator;
  for (auto it = entries_.begin(); it != entries_.end();) {
    LiteRtLmEngineEntry* e = it->second.get();
    if (e == skip) {
      ++it;
      continue;
    }
    // Stale: key was normalised with iosPoisoned=false → GPU. Now
    // iosPoisoned=true, future fromConfig() returns CPU keys → this entry
    // unreachable forever.
    const bool stale = (e->key.accelerator == Accel::GPU ||
                        e->key.visionAccelerator == Accel::GPU);
    if (!stale) {
      ++it;
      continue;
    }
    if (e->refCount > 0 || e->state == LiteRtLmEngineState::LOADING) {
      // Active lease or in-flight load: mark for deferred eviction.
      e->pendingEviction = true;
      ++it;
    } else {
      // IDLE / LOAD_COMPLETING / UNLOADED: safe to erase immediately.
      it = entries_.erase(it);
    }
  }
#else
  (void)skip;
#endif
}

size_t getModelFileSize(const std::string& path) {
  struct stat st;
  if (stat(path.c_str(), &st) == 0) {
    return static_cast<size_t>(st.st_size);
  }
  return 0;
}

void LiteRtLmEnginePool::evictEntryLocked(LiteRtLmEngineEntry* entry) {
  auto now = std::chrono::steady_clock::now();
  auto residency_ms = std::chrono::duration_cast<std::chrono::milliseconds>(now - entry->loadTime);
  runtime::RuntimeMemoryReporter::recordModelResidency(residency_ms);

  runtime::RuntimeMemoryReporter::trackModelWeights(
      entry->config.modelPath, getModelFileSize(entry->config.modelPath), false);
  LiteRtLmEngineKey keyCopy = entry->key;
  entry->state = LiteRtLmEngineState::EVICTING;
  entry->engine.reset();
  entries_.erase(keyCopy);
}

void LiteRtLmEnginePool::evictLruIfAtCapacityLocked() {
  if (activeEngineCountLocked() < config_.maxLoadedModels) return;
  LiteRtLmEngineEntry* lru = findLruIdleEntryLocked();
  if (!lru) return;
  evictEntryLocked(lru);
}

std::shared_future<absl::Status> LiteRtLmEnginePool::startLoadingLocked(
    LiteRtLmEngineEntry* entry) {
  std::promise<absl::Status> promise;
  auto shared = promise.get_future().share();
  entry->loadFuture = shared;

  // Fix 1: store thread (no detach) so it can be joined in the destructor.
  loadingThreads_.emplace_back([this, entry, p = std::move(promise)]() mutable {
    absl::StatusOr<EngineCreationResult> result;
    try {
      result = creator_(entry->config);
    } catch (const std::bad_optional_access&) {
      result = absl::InternalError("engine creation threw bad_optional_access");
    } catch (const std::exception& ex) {
      result = absl::InternalError(std::string("engine creation threw: ") +
                                   ex.what());
    }

    absl::Status finalStatus;
    {
      std::lock_guard<std::mutex> lk(mutex_);
      bool cancelled = entry->pendingEviction;
      if (result.ok() && !cancelled) {
        entry->engine = std::move(result->engine);
        entry->facts = std::move(result->facts);
        entry->loadTime = std::chrono::steady_clock::now();
        entry->lastUsed = entry->loadTime;
        // Fix 6: transition to LOAD_COMPLETING (not IDLE) before releasing the
        // lock.  LOAD_COMPLETING prevents LRU eviction in the window between
        // lock release and set_value(), which would otherwise leave the
        // acquirer waiting on a future that resolves OK but whose entry has
        // been evicted. The acquirer transitions LOAD_COMPLETING → LOADED after
        // future.get().
        entry->state = LiteRtLmEngineState::LOAD_COMPLETING;
        finalStatus = absl::OkStatus();
        
        runtime::RuntimeMemoryReporter::trackModelWeights(
            entry->config.modelPath, getModelFileSize(entry->config.modelPath), true);

        // TODO(Phase 3): Report MULTIMODAL_BUFFERS when vision/audio enabled.
        // Currently LiteRT-LM doesn't expose these buffer sizes explicitly.

        runtime::RuntimeHost::instance().eventBus().publish({
            runtime::RuntimeEventType::MODEL_LOADED,
            runtime::telemetry::kLiteRtLmEnginePool,
            entry->config.modelPath
        });

        // iOS device: if iosPoisoned was set during this load (wrong-arch Metal
        // dylib SIGSEGV caught by the probe), evict all other GPU-keyed pool
        // entries now. Those entries were keyed with iosPoisoned=false; future
        // fromConfig() calls return CPU keys, so they are permanently
        // unreachable — a pool capacity leak. skip=entry: the in-flight entry
        // must not be erased while being written.
        if (healthState_->iosPoisoned.load(std::memory_order_acquire)) {
          evictStalePoisonedKeysLocked(entry);
        }
      } else {
        entry->state = LiteRtLmEngineState::UNLOADED;
        entry->engine.reset();
        entry->loadFuture = {};
        LiteRtLmEngineKey keyCopy = entry->key;
        entries_.erase(keyCopy);
        finalStatus = cancelled
                          ? absl::CancelledError("engine evicted during load")
                          : result.status();
      }
    }
    p.set_value(finalStatus);
  });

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
        case LiteRtLmEngineState::LOAD_COMPLETING:
          // Fix 6: LOAD_COMPLETING → LOADED: data is written; safe to use.
          ++entry->refCount;
          entry->state = LiteRtLmEngineState::LOADED;
          entry->lastUsed = std::chrono::steady_clock::now();
          runtime::RuntimeMemoryReporter::recordModelReuse(true);
          return LiteRtLmEngineLease(entry, this);

        case LiteRtLmEngineState::LOADING:
          future = entry->loadFuture;
          break;

        case LiteRtLmEngineState::EVICTING:
          return absl::UnavailableError("engine is being evicted");

        case LiteRtLmEngineState::UNLOADED:
          entries_.erase(it);
          break;
      }
    }

    if (!future.valid()) {
      runtime::RuntimeMemoryReporter::recordModelReuse(false);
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

  absl::Status status = future.get();
  if (!status.ok()) return status;

  // Re-acquire lock; transition LOAD_COMPLETING → LOADED (Fix 6).
  {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = entries_.find(key);
    if (it == entries_.end()) {
      return absl::UnavailableError("engine entry removed after load");
    }
    LiteRtLmEngineEntry* entry = it->second.get();
    // Another concurrent waiter may have already transitioned to LOADED.
    if (entry->state != LiteRtLmEngineState::LOAD_COMPLETING &&
        entry->state != LiteRtLmEngineState::LOADED) {
      return absl::UnavailableError("unexpected engine state after load");
    }
    ++entry->refCount;
    entry->state = LiteRtLmEngineState::LOADED;
    entry->lastUsed = std::chrono::steady_clock::now();
    if (entry->state != LiteRtLmEngineState::LOAD_COMPLETING) {
      entry->loadFuture = {};  // clear once first waiter transitions
    }
    return LiteRtLmEngineLease(entry, this);
  }
}

void LiteRtLmEnginePool::preloadEngine(const LiteRtLmEngineKey& key,
                                       const EngineConfig& config) {
  std::lock_guard<std::mutex> lock(mutex_);

  auto it = entries_.find(key);
  if (it != entries_.end()) {
    auto s = it->second->state;
    if (s == LiteRtLmEngineState::LOADING ||
        s == LiteRtLmEngineState::LOAD_COMPLETING ||
        s == LiteRtLmEngineState::LOADED || s == LiteRtLmEngineState::IDLE) {
      return;
    }
    if (s == LiteRtLmEngineState::UNLOADED) entries_.erase(it);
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
      case LiteRtLmEngineState::LOAD_COMPLETING:
        evictEntryLocked(entry);
        return;

      case LiteRtLmEngineState::LOADED:
        entry->pendingEviction = true;
        return;

      case LiteRtLmEngineState::LOADING:
        entry->pendingEviction = true;
        loadFuture = entry->loadFuture;
        break;

      case LiteRtLmEngineState::UNLOADED:
      case LiteRtLmEngineState::EVICTING:
        return;
    }
  }

  if (loadFuture.valid()) loadFuture.get();
}

void LiteRtLmEnginePool::evictAllIdle() {
  std::lock_guard<std::mutex> lock(mutex_);
  std::vector<LiteRtLmEngineEntry*> toEvict;
  for (const auto& [k, e] : entries_) {
    if (e->state == LiteRtLmEngineState::IDLE ||
        e->state == LiteRtLmEngineState::LOAD_COMPLETING) {
      toEvict.push_back(e.get());
    }
  }
  for (auto* entry : toEvict) evictEntryLocked(entry);
}

void LiteRtLmEnginePool::onMemoryPressure() { evictAllIdle(); }

void LiteRtLmEnginePool::releaseLease(LiteRtLmEngineEntry* entry) {
  std::lock_guard<std::mutex> lock(mutex_);

  auto it = entries_.find(entry->key);
  if (it == entries_.end() || it->second.get() != entry) return;

  // Fix 16: plain int, accessed under mutex — no atomic decrement needed.
  int prev = entry->refCount--;
  if (prev != 1) return;  // other leases remain

  if (entry->pendingEviction) {
    LiteRtLmEngineKey keyCopy = entry->key;
    entry->engine.reset();
    entries_.erase(keyCopy);
  } else {
    entry->state = LiteRtLmEngineState::IDLE;
    entry->lastUsed = std::chrono::steady_clock::now();
  }
}

// ─── Accessors ────────────────────────────────────────────────────────────────

LiteRtLmEngineState LiteRtLmEnginePool::engineState(
    const LiteRtLmEngineKey& key) const {
  std::lock_guard<std::mutex> lock(mutex_);
  auto it = entries_.find(key);
  if (it == entries_.end()) return LiteRtLmEngineState::UNLOADED;
  return it->second->state;
}

int LiteRtLmEnginePool::engineRefCount(const LiteRtLmEngineKey& key) const {
  std::lock_guard<std::mutex> lock(mutex_);
  auto it = entries_.find(key);
  if (it == entries_.end()) return 0;
  return it->second->refCount;
}

std::vector<LiteRtLmEngineKey> LiteRtLmEnginePool::loadedEngineKeys() const {
  std::lock_guard<std::mutex> lock(mutex_);
  std::vector<LiteRtLmEngineKey> keys;
  for (const auto& [k, e] : entries_) {
    switch (e->state) {
      case LiteRtLmEngineState::LOADED:
      case LiteRtLmEngineState::IDLE:
      case LiteRtLmEngineState::LOAD_COMPLETING:
        keys.push_back(k);
        break;
      default:
        break;
    }
  }
  return keys;
}

EngineCreationTier LiteRtLmEnginePool::creationTier(
    const LiteRtLmEngineKey& key) const {
  std::lock_guard<std::mutex> lock(mutex_);
  auto it = entries_.find(key);
  if (it == entries_.end()) return EngineCreationTier::REQUESTED;
  return it->second->facts.tier;
}

bool LiteRtLmEnginePool::visionAvailable(const LiteRtLmEngineKey& key,
                                         bool configDefault) const {
  std::lock_guard<std::mutex> lock(mutex_);
  auto it = entries_.find(key);
  if (it == entries_.end()) return configDefault;
  const auto& e = *it->second;
  if (e.state == LiteRtLmEngineState::LOADED ||
      e.state == LiteRtLmEngineState::IDLE ||
      e.state == LiteRtLmEngineState::LOAD_COMPLETING) {
    return e.facts.visionAvailable;
  }
  return configDefault;
}

bool LiteRtLmEnginePool::audioAvailable(const LiteRtLmEngineKey& key,
                                        bool configDefault) const {
  std::lock_guard<std::mutex> lock(mutex_);
  auto it = entries_.find(key);
  if (it == entries_.end()) return configDefault;
  const auto& e = *it->second;
  if (e.state == LiteRtLmEngineState::LOADED ||
      e.state == LiteRtLmEngineState::IDLE ||
      e.state == LiteRtLmEngineState::LOAD_COMPLETING) {
    return e.facts.audioAvailable;
  }
  return configDefault;
}

ModalitiesProbed LiteRtLmEnginePool::modalitiesProbed(
    const LiteRtLmEngineKey& key) const {
  std::lock_guard<std::mutex> lock(mutex_);
  auto it = entries_.find(key);
  if (it == entries_.end()) return {};
  return it->second->facts.probed;
}

ModelCapabilities LiteRtLmEnginePool::modelCapabilities(
    const LiteRtLmEngineKey& key) const {
  std::lock_guard<std::mutex> lock(mutex_);
  auto it = entries_.find(key);
  if (it == entries_.end()) return {};
  return it->second->facts.caps;
}

::litert::lm::Backend LiteRtLmEnginePool::visionBackendActual(
    const LiteRtLmEngineKey& key) const {
  std::lock_guard<std::mutex> lock(mutex_);
  auto it = entries_.find(key);
  if (it == entries_.end()) return ::litert::lm::Backend::CPU;
  return it->second->facts.visionBackendActual;
}

bool LiteRtLmEnginePool::visionDegraded(const LiteRtLmEngineKey& key) const {
  std::lock_guard<std::mutex> lock(mutex_);
  auto it = entries_.find(key);
  if (it == entries_.end()) return false;
  return it->second->facts.visionDegraded;
}

}  // namespace cortexkernel::litertlm

// ─── Shared-library log level initialisation ─────────────────────────────────
#ifdef CK_LITERTLM_SHARED
#if defined(__ANDROID__)
extern "C" JNIEXPORT jint JNI_OnLoad(JavaVM* /*vm*/, void* /*reserved*/) {
  litert::lm::SetMinLogSeverity(litert::lm::LogSeverity::kError);
  return JNI_VERSION_1_6;
}
#endif
#endif

#endif  // CK_WITH_LITERTLM
