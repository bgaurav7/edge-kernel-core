#pragma once

#include "LiteRtLmEngineConfig.h"
#include "LiteRtLmEngineLease.h"
#include "LiteRtLmGpuHealthState.h"
#include "LiteRtLmModelCapabilities.h"

#ifdef CK_WITH_LITERTLM
#include <chrono>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "absl/status/status.h"
#include "absl/status/statusor.h"
#include "runtime/engine/engine.h"

namespace cortexkernel::litertlm {

namespace ai = ::cortexkernel::core::ai;
// Lookup key for a pool entry. Two configs with the same model path,
// accelerator, and modality flags share one Engine instance.
struct LiteRtLmEngineKey {
  std::string modelPath;
  ai::AiAccelerator accelerator = ai::AiAccelerator::CPU;
  bool enableVision = false;
  bool enableAudio = false;
  // Two engines using the same model/flags but different vision/audio backends
  // must be separate pool entries — include them in the key.
  ai::AiAccelerator visionAccelerator = ai::AiAccelerator::GPU;
  ai::AiAccelerator audioAccelerator = ai::AiAccelerator::CPU;

  bool operator==(const LiteRtLmEngineKey&) const noexcept;

  // Derives a canonical pool key from a config.  Normalises AUTO accelerators
  // and substitutes CPU for GPU when a platform poison flag is set.  Reads from
  // processGpuHealthState() by default; the two-arg overload accepts an
  // injected GpuHealthState for test isolation.
  static LiteRtLmEngineKey fromConfig(const EngineConfig& config);
  static LiteRtLmEngineKey fromConfig(const EngineConfig& config,
                                      const GpuHealthState& health);
};

struct LiteRtLmEngineKeyHash {
  std::size_t operator()(const LiteRtLmEngineKey&) const noexcept;
};

enum class LiteRtLmEngineState {
  UNLOADED,         // not in memory
  LOADING,          // background thread running; data not yet written
  LOAD_COMPLETING,  // Fix 6: data written under lock, promise not yet set_value'd.
                    // Not eligible for LRU eviction (prevents evict-during-set_value race).
  LOADED,           // in memory, refCount >= 1
  IDLE,             // in memory, refCount == 0 (eligible for LRU eviction)
  EVICTING          // transitioning to UNLOADED
};

// Which fallback tier was used during engine creation.
enum class EngineCreationTier {
  REQUESTED,       // Tier 1 — exactly as configured
  CPU_MODALITIES,  // Tier 2 — vision/audio on CPU (GPU unavailable)
  TEXT_ONLY        // Tier 3 — no vision, no audio (all modality backends failed)
};

// Fix 15: Distinguishes "ran and passed", "ran and failed", and "not attempted".
// Previous bool fields in ModalitiesProbed only encoded "ran" vs "not ran",
// hiding whether a probe failure caused a fallback.
enum class ProbeResult : uint8_t {
  kNotRun = 0,  // probe not attempted (CPU vision, probe disabled, text-only, etc.)
  kPassed = 1,  // probe ran and inference succeeded
  kFailed = 2   // probe ran but inference failed — engine fell back to lower tier
};

// Tracks which modality executors were validated by a live probe during creation.
struct ModalitiesProbed {
  ProbeResult vision = ProbeResult::kNotRun;
  ProbeResult audio  = ProbeResult::kNotRun;
};

// Fix 8: Common runtime facts produced by engine creation, eliminating manual
// field-by-field copying between LiteRtLmEngineEntry and EngineCreationResult.
struct EngineRuntimeFacts {
  EngineCreationTier tier = EngineCreationTier::REQUESTED;
  bool visionAvailable = false;
  bool audioAvailable = false;
  ModalitiesProbed probed;
  ModelCapabilities caps;
  // Actual vision backend in use after fallback.
  ::litert::lm::Backend visionBackendActual = ::litert::lm::Backend::CPU;
  // True when GPU vision was requested but CPU was substituted (Tier 2).
  bool visionDegraded = false;
};

struct LiteRtLmEngineEntry {
  LiteRtLmEngineKey key;
  EngineConfig config;
  std::unique_ptr<::litert::lm::Engine> engine;
  LiteRtLmEngineState state = LiteRtLmEngineState::UNLOADED;
  int refCount = 0;  // Fix 16: plain int — always accessed under mutex_; atomic unnecessary
  std::chrono::steady_clock::time_point lastUsed;
  std::shared_future<absl::Status> loadFuture;
  bool pendingEviction = false;
  EngineRuntimeFacts facts;  // Fix 8: composed struct
};

struct LiteRtLmEnginePoolConfig {
  int maxLoadedModels = 3;
  int idleEvictionSeconds = 300;
  bool evictOnMemoryPressure = true;
};

// Extended creation result returned by the internal creator.
struct EngineCreationResult {
  std::unique_ptr<::litert::lm::Engine> engine;
  EngineRuntimeFacts facts;  // Fix 8: composed struct
};

// TODO(runtime-extraction): Extract scheduler/pooling logic to core::ai::runtime
// ADR: cortexkernel/docs/adrs/001-runtime-extraction.md
// Owner: runtime (scheduling/resource management)
// Memory limits and model loading should be governed by the runtime platform,
// delegating only backend-specific engine creation to LiteRT adapter.
class LiteRtLmEnginePool {
 public:
  // Public creator type — backward-compatible with existing tests.
  using EngineCreator =
      std::function<absl::StatusOr<std::unique_ptr<::litert::lm::Engine>>(
          const EngineConfig&)>;

  // Fix 4: healthState=nullptr uses processGpuHealthState() (process-wide
  // singleton). Inject a local GpuHealthState in tests to prevent cross-test
  // poison contamination.
  explicit LiteRtLmEnginePool(LiteRtLmEnginePoolConfig config = {},
                              GpuHealthState* healthState = nullptr);
  LiteRtLmEnginePool(LiteRtLmEnginePoolConfig config, EngineCreator creator,
                     GpuHealthState* healthState = nullptr);
  ~LiteRtLmEnginePool();

  absl::StatusOr<LiteRtLmEngineLease> acquireEngine(
      const LiteRtLmEngineKey& key, const EngineConfig& config);
  void preloadEngine(const LiteRtLmEngineKey& key, const EngineConfig& config);
  void evictEngine(const LiteRtLmEngineKey& key);
  void evictAllIdle();
  void onMemoryPressure();

  LiteRtLmEngineState engineState(const LiteRtLmEngineKey& key) const;
  int engineRefCount(const LiteRtLmEngineKey& key) const;
  std::vector<LiteRtLmEngineKey> loadedEngineKeys() const;

  EngineCreationTier creationTier(const LiteRtLmEngineKey& key) const;
  bool visionAvailable(const LiteRtLmEngineKey& key, bool configDefault) const;
  bool audioAvailable(const LiteRtLmEngineKey& key, bool configDefault) const;
  ModalitiesProbed modalitiesProbed(const LiteRtLmEngineKey& key) const;
  ::litert::lm::Backend visionBackendActual(const LiteRtLmEngineKey& key) const;
  bool visionDegraded(const LiteRtLmEngineKey& key) const;
  ModelCapabilities modelCapabilities(const LiteRtLmEngineKey& key) const;

  // Fix 4: accessor for the injected (or process-wide) health state.
  GpuHealthState& healthState() noexcept { return *healthState_; }

 private:
  using EngineCreatorEx =
      std::function<absl::StatusOr<EngineCreationResult>(const EngineConfig&)>;

  void releaseLease(LiteRtLmEngineEntry* entry);
  std::shared_future<absl::Status> startLoadingLocked(
      LiteRtLmEngineEntry* entry);
  void evictEntryLocked(LiteRtLmEngineEntry* entry);
  void evictLruIfAtCapacityLocked();
  int activeEngineCountLocked() const;
  LiteRtLmEngineEntry* findLruIdleEntryLocked() const;
  // Evicts pool entries whose keys were derived with iosPoisoned=false (GPU key)
  // but are now unreachable because iosPoisoned=true makes all future keys CPU.
  // No-op on non-iOS-device builds. skip must not be erased (in-flight entry).
  void evictStalePoisonedKeysLocked(LiteRtLmEngineEntry* skip = nullptr);

  LiteRtLmEnginePoolConfig config_;
  EngineCreatorEx creator_;
  mutable std::mutex mutex_;
  std::unordered_map<LiteRtLmEngineKey, std::unique_ptr<LiteRtLmEngineEntry>,
                     LiteRtLmEngineKeyHash>
      entries_;
  GpuHealthState* healthState_;  // Fix 4: never null after construction
  std::vector<std::thread> loadingThreads_;  // Fix 1: joined in destructor

  friend class LiteRtLmEngineLease;
};

}  // namespace cortexkernel::litertlm

#endif  // CK_WITH_LITERTLM
