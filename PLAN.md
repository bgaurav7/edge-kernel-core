E1 — Engine lifecycle & pool
The foundation everything else depends on. No other epic is reliably testable until this is correct.
Stories:

Load a model, verify LOADED state and refCount=1
Request same model twice concurrently, verify loaded once not twice
Release all leases, verify transitions to IDLE
Trigger LRU eviction when pool is at capacity, verify correct model evicted
Request eviction while request in-flight, verify deferred until refCount=0
OS memory pressure callback, verify idle models evicted immediately
Load model with missing file, verify clean error not crash
Load model with corrupt file, verify clean error not crash

End-to-end test: load two models, fire requests to both simultaneously, release one, verify it evicts after idle timeout while the other stays loaded.

E2 — Chat completion (stateless path)
The core connector behavior before session optimisation is added.
Stories:

Single turn USER → ASSISTANT
Multi-turn history replay (3 turns minimum)
ExecutionSettings.temperature reaches SessionConfig
ExecutionSettings.maxTokens reaches SetMaxOutputTokens
ExecutionSettings.topP reaches LiteRtLmSamplerParams
FinishReason.STOP vs FinishReason.LENGTH correctly mapped
Empty history returns error, not crash
History with SYSTEM message correctly placed in Preface
fetchModelInfo returns correct modelId and attributes

End-to-end test: three-turn conversation, verify assistant response is coherent and references prior turns, verify InferenceResult.text is non-empty, verify finishReason is STOP.

E3 — Streaming
Stories:

onChunk fires at least once per response
Each StreamChunk.text is delta only — not accumulated
onComplete fires exactly once after last chunk
onError fires instead of onComplete on inference failure
Neither onComplete nor onError fires twice
Cancellation mid-stream releases resources cleanly
waitTimeoutSeconds from LiteRtLmSettings is respected — onError fires on timeout
Streaming result accumulated equals blocking result for same input

End-to-end test: stream a response, accumulate all chunks, compare accumulated text to SendMessage blocking result on identical input. Verify they match.

E4 — Session & KV-cache reuse
This is G-01 and G-06. The highest-value performance epic.
Stories:

ConnectorSession created on first runCompletion call
Second call with history extension reuses Conversation, does not recreate
Second call with modified history recreates Conversation and replays
Second call with completely different history recreates Conversation
Session is destroyed when connector is destroyed
Two connectors with same model have independent sessions
Prefix-diff correctly identifies extension vs non-extension for 10-turn history

End-to-end test: measure time for turn 1 vs turn 5 in same session. Turn 5 should be significantly faster than if it were replaying from scratch. Verify with a timing assertion — turn N time should not grow linearly with N.

E5 — Tool calling
Stories:

ToolDefinition list correctly serialised into Preface.tools JSON
All six ToolParameter types (string, number, boolean, array, object, enum) correctly serialised
Model response with tool call correctly extracted into List<ToolCall>
ToolCall.arguments correctly parsed from model JSON
ToolResult with structured Gemma4 form correctly formatted as next message
ToolResult.isError = true correctly communicated to model
Multiple tool calls in single response all extracted
Tool result followed by natural language response completes correctly
ToolChoice.NONE correctly suppresses tool calling
ToolChoice.REQUIRED correctly forces tool call

End-to-end test: register a get_weather tool, send "what is the weather in Mumbai", verify model returns a ToolCall for get_weather with location=Mumbai, send back ToolResult, verify model generates a natural language response incorporating the result.

E6 — Embedding generation
Independent of E2–E5. Can be developed in parallel.
Stories:

generateEmbedding returns List<Double> of correct dimension
L2 norm of normalised embedding equals 1.0 within tolerance
normalizeEmbeddings = false returns unnormalised vector
Two semantically similar texts produce embeddings with cosine similarity > 0.8
Two semantically dissimilar texts produce embeddings with cosine similarity < 0.3
generateEmbeddings loop produces same results as individual generateEmbedding calls
GPU fallback to CPU when GPU unavailable
embeddingDimensions IDL field correctly wires to EmbeddingSessionConfig

End-to-end test: embed "cat" and "kitten", verify cosine similarity > 0.8. Embed "cat" and "automobile", verify cosine similarity < 0.3. Verify L2 norm = 1.0 ± 0.001.

E7 — Multimodal (vision + audio)
Gated on model availability. Gemma-4 supports vision — audio needs a different model.
Stories:

ContentPart with type=IMAGE and path correctly formatted as LiteRtLm image message
ContentPart with type=IMAGE and imageData (base64 blob) correctly formatted
ContentPart with type=AUDIO and path correctly formatted
Mixed text + image content array correctly ordered
Vision backend correctly initialised when enableVision=true
Audio backend correctly initialised when enableAudio=true
enableVision=false with image input returns error not crash
Multiple images in single message all processed

End-to-end test: send an image of text with prompt "what does this say", verify response contains the text from the image. This is the only E7 test that requires a real multimodal model.

E8 — Multi-backend & concurrency
Depends on E1–E4 being complete. The final integration epic.
Stories:

Same model registered twice with NPU and GPU serviceId, both work independently
NPU backend fails to load, allowFallback=true falls back to GPU
GPU backend fails, falls back to CPU
Two simultaneous runCompletion calls on same connector complete without corruption
Two connectors using same model simultaneously share one Engine instance (verified via pool refCount=2)
Three simultaneous requests to same connector queue correctly if serialised
Pool correctly handles two different models loaded simultaneously
Unloading one model does not affect in-flight requests on another model

End-to-end test: fire five concurrent requests to the same connector, verify all five return coherent non-empty responses, verify none corrupted each other's output, verify Engine was loaded exactly once.

Execution order recommendation
Sprint 1:  E1 + E2          ← foundation + basic chat
Sprint 2:  E3 + E4          ← streaming + KV-cache (highest perf value)
Sprint 3:  E5               ← tool calling (highest feature value)
Sprint 4:  E6               ← embeddings (independent, can parallelise with E3/E4)
Sprint 5:  E7               ← multimodal (model dependent, may slip)
Sprint 6:  E8               ← concurrency (needs all prior epics stable)
E6 can be pulled into Sprint 2 if there is bandwidth — it has no dependency on E2–E5. E7 and E8 should not be started until E1–E5 are fully green including integration tests, because bugs in those epics will surface as flaky failures in E7 and E8 and be hard to isolate.