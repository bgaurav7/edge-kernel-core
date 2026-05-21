# Shared Flows and Datasets

This directory is the **single source of truth** for all automated test flows and
datasets used by the SK Sample App on Android and iOS.

## Structure

```
shared/
├── flows/          ← JSON flow definitions (23 files)
└── datasets/       ← Test datasets
    ├── mmlu_subset.json     ← 100 MMLU MCQ questions (Epic 9 accuracy benchmark)
    └── memory_entries.json  ← 200 factual entries (reserved for future Memory epic)
```

## Flow Files

| File | Tag | Description |
|---|---|---|
| `lifecycle_load_unload.json` | auto | Load and unload the model |
| `lifecycle_warmup_bench.json` | bench | Warm-up timing |
| `lifecycle_backend_compare.json` | auto | CPU vs auto backend load |
| `connector_single_turn.json` | auto | Single-turn chat completion |
| `connector_multi_turn.json` | auto | Multi-turn with context reference |
| `connector_system_prompt.json` | auto | System prompt adherence |
| `connector_streaming.json` | auto | Streaming with TTFT assertion |
| `token_generation_bench.json` | bench | Token generation via connector.generate |
| `backend_availability.json` | auto | Verify CPU/GPU/NPU availability |
| `backend_cpu_auto.json` | auto | CPU backend inference |
| `backend_gpu_auto.json` | auto | GPU backend inference (skips if unavailable) |
| `backend_cpu_bench.json` | bench | CPU repeated inference with accumulate_metrics |
| `backend_gpu_bench.json` | bench | GPU repeated inference |
| `backend_npu_bench.json` | bench | NPU bench (Android-only; graceful fail on iOS) |
| `backend_compare_bench.json` | bench | CPU vs GPU head-to-head comparison |
| `tool_single.json` | auto | Single tool selection |
| `tool_multiple.json` | auto | Multi-tool discrimination |
| `tool_failure.json` | auto | Tool error handling |
| `tool_chained.json` | auto | Two-step tool chain |
| `tool_constrained_decode.json` | auto | Constrained tool JSON decoding |
| `accuracy_mmlu.json` | bench | 100-question MMLU accuracy benchmark |
| `perf_token_gen.json` | bench | TTFT + decode throughput (10 iterations) |
| `perf_token_gen_long.json` | bench | Prefill latency with long prompt |

## Step Type Reference

All step type strings below must be registered in `FlowRegistry.registerAll()` on both
platforms before any flow runs.

| Step Type | Epic | Notes |
|---|---|---|
| `lifecycle.load_model` | 3 | |
| `lifecycle.warm_up` | 3 | |
| `lifecycle.unload_model` | 3 | |
| `connector.create_conversation` | 4 | |
| `connector.send_message` | 4 | |
| `connector.send_streaming` | 4 | |
| `connector.generate` | 4 | |
| `connector.close_conversation` | 4 | |
| `connector.assert_not_empty` | 4 | |
| `connector.assert_contains` | 4 | |
| `connector.assert_context_reference` | 4 | |
| `connector.assert_constrained_output` | 4 | |
| `connector.assert_first_chunk_ms` | 4 | |
| `backend.select` | 5 | |
| `backend.run_inference` | 5 | |
| `backend.record_metrics` | 5 | |
| `backend.accumulate_metrics` | 5 | |
| `backend.assert_backend_used` | 5 | |
| `backend.assert_backend_available` | 5 | |
| `tooluse.send_with_tools` | 6 | |
| `tooluse.inject_tool_result` | 6 | |
| `tooluse.inject_tool_failure` | 6 | |
| `tooluse.assert_tool_called` | 6 | |
| `tooluse.assert_correct_tool` | 6 | |
| `tooluse.assert_fallback` | 6 | |
| `tooluse.assert_no_side_effect` | 6 | |
| `tooluse.validate_tool_call_json` | 6 | |
| `benchmark.load_dataset` | 9 | |
| `benchmark.answer_mcq` | 9 | |
| `benchmark.score_accuracy` | 9 | |
| `benchmark.assert_accuracy_above` | 9 | |
| `perf.generate` | 10 | |
| `perf.measure_prefill` | 10 | |
| `perf.record_metrics` | 10 | |

## Adding a New Flow

1. Author `my_new_test.json` using only registered step types.
2. Place it in `shared/flows/`.
3. Add the filename to the relevant `BaseTest.flowFiles()` list on both platforms.
4. Android: the pre-build copy task picks it up automatically on next build.
5. iOS: Xcode folder reference auto-discovers it (no Xcode project change needed).

If the flow needs a new step type, implement the step and register it in
`FlowRegistry.registerAll()` on both platforms first.

## Platform Wiring

### Android

The sample app depends on `CortexKernelCore`, `CortexKernelMemory`, and
`CortexKernelAiLiteRtLm` from **Maven Local** (`make platform a` in the repo root).
Version is read from `samples/android/gradle.properties` (`cortexKernelVersion`).

`build.gradle.kts` registers two pre-build copy tasks:

```kotlin
tasks.register<Copy>("copySharedFlows") {
    from(rootProject.file("../shared/flows"))
    into(layout.projectDirectory.dir("src/main/assets/flows"))
}
tasks.named("preBuild") { dependsOn("copySharedFlows", "copySharedDatasets") }
```

Files from `shared/flows/` are copied to `app/src/main/assets/flows/` before every
build. The runtime reads them with `context.assets.open("flows/<name>.json")`.

### iOS

In Xcode, drag `samples/shared/flows/` into the project navigator and select
**"Create folder references"** (blue folder icon, not yellow group icon). Do the same
for `samples/shared/datasets/`. This keeps the directory structure intact in the
bundle so `Bundle.main.url(forResource:withExtension:subdirectory:)` can find files
by subdirectory.

Verify in a unit test:
```swift
let url = Bundle.main.url(forResource: "connector_single_turn",
                          withExtension: "json",
                          subdirectory: "flows")
assert(url != nil, "flows/connector_single_turn.json not found in bundle")
```

## Multimodal `ContentPart` contract

Image and audio parts use **`data` (base64, no line wraps) + `mimeType`**. The kernel does not download URLs or read files from paths in `data`.

| Layer | Helper |
|---|---|
| C++ core | `ContentPartBuilder::from_image_bytes` / `from_audio_bytes` |
| C++ tests | `test/testutil/MediaContentParts.h` (`imagePartFromFile`, `audioPartFromFile`) |
| Android bench | `bench/media/MediaContentParts.kt` |
| iOS bench | `MediaContentParts.swift` |

Typical MIME types: `image/jpeg`, `audio/wav` (16 kHz mono WAV with RIFF header for audio models).

Do not put filesystem paths in `data`; read bytes in the app and base64-encode before calling the connector.

## Validation

Validate all flow files before any release:

```bash
# Check JSON syntax for every flow
for f in shared/flows/*.json; do
  jq . "$f" > /dev/null && echo "OK: $f" || echo "FAIL: $f"
done

# Check mmlu_subset.json integrity
jq length shared/datasets/mmlu_subset.json          # → 100
jq '[.[].id] | unique | length' shared/datasets/mmlu_subset.json  # → 100
jq '[.[].answer] | group_by(.) | map({key:.[0],count:length})' shared/datasets/mmlu_subset.json

# Check memory_entries.json integrity
jq length shared/datasets/memory_entries.json       # → 200
jq '[.[].id] | unique | length' shared/datasets/memory_entries.json  # → 200
```
