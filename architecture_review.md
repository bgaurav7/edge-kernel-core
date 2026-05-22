# CortexKernel Architectural Review & Runtime Improvement Plan

## 1. Executive Summary
CortexKernel offers a robust foundation for an on-device AI Agent SDK, seamlessly wrapping the LiteRT-LM runtime with cross-platform bindings via Gluecodium. It correctly tackles difficult mobile engineering issues such as multimodal mapping, token budgeting, multi-tier fallback chains, and session history management.
However, it currently exhibits signs of early-stage scaling bottlenecks. The runtime model is fundamentally a synchronous, unconstrained "dumb wrapper" over LiteRT-LM. To achieve production-grade readiness for multi-agent workloads on constrained mobile devices, the architecture must transition to an active, cooperative runtime governor. Key transformations required include replacing unconstrained detached threads with a centralized inference scheduler, moving from simple LRU engine pooling to proactive model orchestration, and abstracting KV cache lifecycles to enable true session multiplexing and memory budgeting.

## 2. Current Architecture Strengths
- **Graceful Fallback Chain:** The three-tier fallback system (`REQUESTED` -> `CPU_MODALITIES` -> `TEXT_ONLY`) handles mobile device fragmentation and hardware inconsistencies gracefully.
- **Multimodal Agnosticism & Sanitization:** Proactive stripping of unavailable modalities (`stripUnavailableModalities`) guarantees that inputs degrade gracefully when hardware backends are absent.
- **Budgeting via Token Estimation & Truncation:** Hardcoded `LiteRtLmTokenEstimator` paired with `LiteRtLmHistoryTruncator` proactively drops image and text turns to prevent catastrophic SIGSEGVs from hitting the unexposed, compiled 512-token KV window of LiteRT-LM.
- **KV Prefix Reuse:** `LiteRtLmHistoryTracker` elegantly tracks conversation fingerprints to distinguish between `EXTENSION` and `RECREATION`, minimizing full-prompt prefilling overhead.
- **Streaming Callback Safety:** `LiteRtLmStreamingContext` properly bounds thread-safe chunk emission, accurately capturing `pre_terminate_fn` conditions to avoid concurrency bugs when tearing down latches.

## 3. Critical Architectural Risks

### **P0: Unbounded Memory Exhaustion & Fragmentation**
- **Severity:** Critical
- **Impact:** System OOM kills, silent SIGSEGVs in NPU/GPU drivers, or severe background app terminations.
- **Affected Modules:** `LiteRtLmEnginePool`, `LiteRtLmEngineLease`.
- **Root Cause:** No active system memory governor; engines are evicted based purely on LRU slot count (`maxLoadedModels = 3` by default), not actual heap/VRAM pressure. Mobile devices cannot reliably hold 3 x 2.6GB Gemma models in memory simultaneously. Unbounded thread creation further increases RSS.
- **Recommended Fix:** Implement `ResourceGovernor` to subscribe to OS memory pressure warnings and cap active RAM. Default `maxLoadedModels` to 1 on mobile.

### **P1: Inference Contention & Thread Starvation**
- **Severity:** High
- **Impact:** Thermal throttling, UI jank, unpredictable inference latency.
- **Affected Modules:** `LiteRtLmChatSession::run_completion_streaming`, `LiteRtLmTextGeneration::run_generation_streaming`.
- **Root Cause:** Asynchronous work is dispatched via `std::thread([]{ ... }).detach()`. Unbounded concurrent requests bypass global rate-limiting, directly contending for the NPU/GPU and OS CPU scheduler simultaneously.
- **Recommended Fix:** Implement a `GlobalInferenceScheduler` acting as an admission controller, queuing inference requests on a cooperative worker thread pool.

### **P2: Opaque KV Cache Lifecycle & Session Coupling**
- **Severity:** Medium
- **Impact:** High context-switching costs when agents change contexts, inability to share common system prompt KV states across different agent invocations.
- **Affected Modules:** `LiteRtLmHistoryTracker`, `LiteRtLmChatSession`.
- **Root Cause:** KV state relies purely on `litert::lm::Conversation` mutability and implicit prefix matching (`diffWithLiteRtConversion`). There is no explicit paging or externalized prefix serialization across multiple sessions.
- **Recommended Fix:** Extract a `KvCacheManager`. If LiteRT exposes KV serialization, implement save/restore. Otherwise, implement hierarchical prompt sharing by multiplexing requests onto a persistent shared `Conversation` instead of recreating them per session.

## 4. Deep Runtime Analysis

### Engine Lifecycle & Pooling
- **Current State:** `LiteRtLmEnginePool` utilizes a monolithic `std::mutex` for pool map operations. While `loadFuture.get()` prevents deadlocks by blocking outside the lock, concurrent request storms for unloaded engines cause multiple waiting threads.
- **Issue:** There is no proactive "warmup" behavior. An agent requesting an unloaded model blocks entirely on the background load.
- **Improvement:** Move towards an explicit `ModelOrchestrator` that preemptively loads models into a "warm standby" state based on predicted agent flow.

### KV Cache Architecture
- **Current State:** The `LiteRtLmHistoryTracker` detects `EXTENSION` vs `RECREATION` by fingerprinting incoming messages against `litert::lm::Conversation` history.
- **Issue:** This is tightly coupled to individual `LiteRtLmChatSession` instances. Multiple sessions cannot easily share a base prompt KV state. Furthermore, static token constants (`kCompiledKvWindow = 512`, `kImageTokens = 256`) are highly specific to a compiled `gemma-4-E2B-it` binary, risking breakage if new models have different flatbuffer dimensions.
- **Improvement:** Abstract the cache into a `KvCacheManager` capable of prefix sharing across multiple agents.

### Thread Management & Concurrency
- **Current State:** Spinning up detached threads (`std::thread(...).detach()`) per completion.
- **Issue:** Detached threads without a thread pool risk CPU oversubscription and thread leak. Big.LITTLE architectures require careful thread affinity (binding intensive decode threads to big cores), which OS scheduling ignores.
- **Improvement:** Introduce a bounded, cooperative `AgentThread` executor.

### Multi-Model Orchestration
- **Current State:** Currently handled by the static `LiteRtLmEnginePool`.
- **Issue:** This pool does not reason about multimodal memory footprints or context constraints, resulting in simplistic LRU eviction.
- **Improvement:** Introduce a `ModelOrchestrator` to coordinate load/unload heuristics, warm standby, and memory-aware model routing.

## 5. LiteRT-LM Integration Assessment

- **Coupling & Leaks:** CortexKernel uses LiteRT's JSON wire format keys (`JsonKeys`) mixed with Metadata Keys. Token estimation explicitly works around LiteRT-LM's lack of runtime bounds-checking to prevent hard crashes.
- **Upgrade Risks:** `fingerprintLiteRtMessage` relies on `nlohmann::ordered_json::dump()` being deterministic for LiteRT messages. Any upstream changes to how LiteRT models messages will break history tracking.
- **Hardening Recommendations:** Decouple token estimation from hardcoded constants by parsing LiteRT's `ModelCapabilities` / flatbuffer metadata during engine load.

## 6. Mobile Performance Analysis

- **Latency:** Startup latency suffers from synchronous model load blocks. First-token latency is acceptable when loaded but degraded by OS thread scheduling of detached threads.
- **Memory Spikes:** Uncoordinated continuous batching or multiple active streams will spike RAM beyond device limits.
- **Thermal:** Sustained continuous generation without decode-tick delays will rapidly trigger thermal throttling on fanless devices.
- **Observability Plan:** There is currently no active telemetry. Implement tracing architecture via `PlatformTelemetry` injection to capture TTFT, TPS, and memory constraints.

## 7. Proposed Future Runtime Architecture

We must move from passive pooling to active orchestration.

### Core Components:
1. **GlobalInferenceScheduler:** Replaces raw thread detachment. Queues inference tasks, prioritizes UI over background tasks, and ensures serialized GPU/NPU access.
2. **ModelOrchestrator:** Replaces the static `maxLoadedModels` pool. Subscribes to memory pressure warnings and proactively unloads or downgrades models.
3. **SessionCoordinator:** Decouples `ChatSession` from the raw `Conversation`, allowing multiple active agent sessions to interleave requests safely via the `GlobalInferenceScheduler`.
4. **ResourceGovernor:** Monitors system RAM and thermal state to enforce backpressure.
5. **KvCacheManager:** Manages system prompt prefixes. Orchestrates paged KV cache allocation or global `Conversation` coordination.

## 8. Improvement Roadmap

### Phase 1: Immediate (Next Release - Stability)
- **Impact:** High (Crash reduction)
- **Complexity:** Low
- **Tasks:**
  - Change default `maxLoadedModels` to 1 on mobile configurations.
  - Replace `std::thread().detach()` with a dedicated `AgentThread` executor to prevent unconstrained thread allocation.

### Phase 2: Short-term (1-2 Months - Concurrency & Telemetry)
- **Impact:** High (UX and Observability)
- **Complexity:** Medium
- **Tasks:**
  - Implement `GlobalInferenceScheduler` for serialized, queue-based inference dispatch.
  - Hook `onMemoryPressure` directly to platform-native callbacks (iOS `dispatch_source_memorypressure`, Android `onTrimMemory`).
  - Expose TTFT and TPS metrics to the LimeIDL layer.

### Phase 3: Medium-term (3-6 Months - Multi-Agent Runtime)
- **Impact:** Transformational
- **Complexity:** High
- **Tasks:**
  - Develop `ModelOrchestrator` for proactive model loading/unloading based on Agent graphs.
  - Decouple `LiteRtLmHistoryTracker` into a global `SessionCoordinator` capable of prefix sharing across multiple agents.
  - Migrate token budgeting from static constants to dynamic readouts from LiteRT flatbuffers.

### Phase 4: Long-term (6+ Months - Advanced Serving)
- **Impact:** Maximum efficiency
- **Complexity:** Very High
- **Tasks:**
  - Continuous Batching (pending LiteRT-LM support).
  - Paged KV Cache memory allocators.
  - Model multiplexing and speculative decoding orchestration.

## 9. Benchmark & Instrumentation Plan

- **Metrics to collect per request:**
  - `time_to_first_token_ms`
  - `decode_tokens_per_second`
  - `prefill_tokens_per_second`
  - `engine_load_duration_ms`
- **Observability:** Introduce a `TelemetryListener` interface in IDL (`idl/core/Kernel.lime`) to publish trace spans (e.g., `StartPrefill`, `StartDecode`, `LoadModel`).

## 10. Final Strategic Recommendations
CortexKernel is built on a solid C++ foundation with excellent IDL code-generation. The strategic pivot now is to stop treating the runtime as a simple library and start treating it as an "Inference Server for Mobile". The architecture must govern resources ruthlessly, prioritize UI thread responsiveness, serialize NPU/GPU access via a central scheduler, and preemptively manage model lifecycles before the OS signals memory starvation. Moving away from standard OS detached threads to a specialized, managed thread pool is paramount.