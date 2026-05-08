#pragma once

#include "LiteRtLmEngineConfig.h"
#include "LiteRtLmEngineLease.h"
#include "LiteRtLmModelCapabilities.h"

#ifdef CK_WITH_LITERTLM
#include "absl/status/status.h"
#include "absl/status/statusor.h"
#include "runtime/engine/engine.h"

#include <atomic>
#include <chrono>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace cortexkernel::litertlm {

// Lookup key for a pool entry. Two configs with the same model path, accelerator,
// and modality flags share one Engine instance.
struct LiteRtLmEngineKey {
  std::string modelPath;
  com::cortexswarm::cortexkernel::ai::litertlm::LiteRtLmAccelerator accelerator =
      com::cortexswarm::cortexkernel::ai::litertlm::LiteRtLmAccelerator::CPU;
  bool enableVision = false;
  bool enableAudio = false;
  // Two engines using the same model/flags but different vision/audio backends
  // must be separate pool entries — include them in the key.
  com::cortexswarm::cortexkernel::ai::litertlm::LiteRtLmAccelerator visionAccelerator =
      com::cortexswarm::cortexkernel::ai::litertlm::LiteRtLmAccelerator::GPU;
  com::cortexswarm::cortexkernel::ai::litertlm::LiteRtLmAccelerator audioAccelerator =
      com::cortexswarm::cortexkernel::ai::litertlm::LiteRtLmAccelerator::CPU;

  bool operator==(const LiteRtLmEngineKey&) const noexcept;

  static LiteRtLmEngineKey fromConfig(const EngineConfig& config);
};

struct LiteRtLmEngineKeyHash {
  std::size_t operator()(const LiteRtLmEngineKey&) const noexcept;
};

enum class LiteRtLmEngineState {
  UNLOADED,   // not in memory
  LOADING,    // creation in progress
  LOADED,     // in memory, refCount >= 1
  IDLE,       // in memory, refCount == 0 (eligible for LRU eviction)
  EVICTING    // transitioning IDLE → UNLOADED
};

// Which fallback tier was used during engine creation.
// Surfaced via fetchModelInfo() attributes for diagnostics.
enum class EngineCreationTier {
  REQUESTED,        // Tier 1 — exactly as configured
  CPU_MODALITIES,   // Tier 2 — vision/audio on CPU (GPU unavailable)
  TEXT_ONLY         // Tier 3 — no vision, no audio (all modality backends failed)
};

struct LiteRtLmEngineEntry {
  LiteRtLmEngineKey key;
  EngineConfig config;
  std::unique_ptr<::litert::lm::Engine> engine;
  LiteRtLmEngineState state = LiteRtLmEngineState::UNLOADED;
  std::atomic<int> refCount{0};
  std::chrono::steady_clock::time_point lastUsed;
  std::shared_future<absl::Status> loadFuture;
  bool pendingEviction = false;
  EngineCreationTier creationTier = EngineCreationTier::REQUESTED;
  bool visionAvailable = false;
  bool audioAvailable = false;
  bool probeActuallyRan = false;
  ModelCapabilities modelCapabilities;
  ::litert::lm::Backend visionBackendActual = ::litert::lm::Backend::CPU;
  bool visionDegraded = false;
};

struct LiteRtLmEnginePoolConfig {
  int maxLoadedModels = 3;
  int idleEvictionSeconds = 300;
  bool evictOnMemoryPressure = true;
};

// Extended creation result returned by the internal creator.
// Carries the engine plus the tier that was actually used and which
// modalities are functional after fallback.
struct EngineCreationResult {
  std::unique_ptr<::litert::lm::Engine> engine;
  EngineCreationTier tier = EngineCreationTier::REQUESTED;
  bool visionAvailable = false;
  bool audioAvailable = false;
  bool probeActuallyRan = false;
  ModelCapabilities modelCapabilities;
  // Actual vision backend in use after fallback.  Equals the requested
  // visionAccelerator only when tier == REQUESTED.
  ::litert::lm::Backend visionBackendActual = ::litert::lm::Backend::CPU;
  // True when GPU vision was requested but CPU was substituted (Tier 2).
  // Surface in UI as "Vision responses may be slow on this device."
  bool visionDegraded = false;
};

class LiteRtLmEnginePool {
 public:
  // Public creator type — backward-compatible with existing tests.
  // Returns just a unique_ptr<Engine>; the pool records REQUESTED tier and
  // uses config flags for vision/audio availability.
  using EngineCreator = std::function<
      absl::StatusOr<std::unique_ptr<::litert::lm::Engine>>(const EngineConfig&)>;

  explicit LiteRtLmEnginePool(LiteRtLmEnginePoolConfig config = {});
  LiteRtLmEnginePool(LiteRtLmEnginePoolConfig config, EngineCreator creator);
  ~LiteRtLmEnginePool();

  // Acquires a lease — loads if UNLOADED, waits if LOADING, re-uses if IDLE/LOADED.
  // Blocks until engine ready. Returns error if pool at capacity (all in use) or
  // if loading fails.
  absl::StatusOr<LiteRtLmEngineLease> acquireEngine(const LiteRtLmEngineKey& key,
                                                   const EngineConfig& config);

  // Starts loading without waiting. No-op if already loading or loaded.
  void preloadEngine(const LiteRtLmEngineKey& key, const EngineConfig& config);

  // Explicit eviction. Deferred if refCount > 0 (pendingEviction flag). Waits
  // for load if LOADING, then evicts immediately.
  void evictEngine(const LiteRtLmEngineKey& key);

  // Evict all IDLE engines immediately.
  void evictAllIdle();

  // Platform memory pressure callback — evicts all IDLE engines.
  void onMemoryPressure();

  // State inspection (for monitoring and tests).
  LiteRtLmEngineState engineState(const LiteRtLmEngineKey& key) const;
  int engineRefCount(const LiteRtLmEngineKey& key) const;
  std::vector<LiteRtLmEngineKey> loadedEngineKeys() const;

  // Tier and modality availability — populated after engine loads.
  // Returns REQUESTED / configDefault when the engine is not yet loaded.
  EngineCreationTier creationTier(const LiteRtLmEngineKey& key) const;
  bool visionAvailable(const LiteRtLmEngineKey& key, bool configDefault) const;
  bool audioAvailable(const LiteRtLmEngineKey& key, bool configDefault) const;
  bool probeActuallyRan(const LiteRtLmEngineKey& key) const;
  ::litert::lm::Backend visionBackendActual(const LiteRtLmEngineKey& key) const;
  bool visionDegraded(const LiteRtLmEngineKey& key) const;
  // Returns static model capabilities detected before engine creation.
  // Returns a zeroed struct when the engine is not yet loaded.
  ModelCapabilities modelCapabilities(const LiteRtLmEngineKey& key) const;

 private:
  // Internal creator type — returns EngineCreationResult with tier metadata.
  using EngineCreatorEx = std::function<
      absl::StatusOr<EngineCreationResult>(const EngineConfig&)>;

  // Called by LiteRtLmEngineLease destructor.
  void releaseLease(LiteRtLmEngineEntry* entry);

  // Starts an async load for entry. Caller must hold mutex_. Returns shared_future
  // that resolves to load status.
  std::shared_future<absl::Status> startLoadingLocked(LiteRtLmEngineEntry* entry);

  // Evicts entry; caller must hold mutex_ and entry->state must be IDLE.
  void evictEntryLocked(LiteRtLmEngineEntry* entry);

  // Evicts LRU IDLE entry if activeCount >= maxLoadedModels.
  void evictLruIfAtCapacityLocked();

  // Count of entries in LOADING, LOADED, or IDLE state.
  int activeEngineCountLocked() const;

  // Returns the IDLE entry with the oldest lastUsed, or nullptr if none.
  LiteRtLmEngineEntry* findLruIdleEntryLocked() const;

  LiteRtLmEnginePoolConfig config_;
  EngineCreatorEx creator_;
  mutable std::mutex mutex_;
  std::unordered_map<LiteRtLmEngineKey,
                     std::unique_ptr<LiteRtLmEngineEntry>,
                     LiteRtLmEngineKeyHash>
      entries_;

  friend class LiteRtLmEngineLease;
};

}  // namespace cortexkernel::litertlm

#endif  // CK_WITH_LITERTLM
