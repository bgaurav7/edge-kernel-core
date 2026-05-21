@preconcurrency import CortexKernelAiLiteRtLm
@preconcurrency import CortexKernelCore
import Foundation

final class StreamingCallbackBridge: StreamingCallback, @unchecked Sendable {
    private let onChunkCb: (StreamingChunk) -> Void
    private let continuation: CheckedContinuation<Void, Error>

    init(onChunk: @escaping (StreamingChunk) -> Void, continuation: CheckedContinuation<Void, Error>) {
        self.onChunkCb    = onChunk
        self.continuation = continuation
    }

    func onChunk(chunk: StreamingChunk) { onChunkCb(chunk) }

    func onComplete(usage: TokenUsage?) { continuation.resume() }

    func onError(message: String) {
        continuation.resume(throwing: NSError(
            domain: "StreamingCallbackBridge",
            code: -1,
            userInfo: [NSLocalizedDescriptionKey: message]
        ))
    }
}

func runStreamingAsync(
    engine: LiteRtLmChatCompletion,
    history: [ChatMessage],
    settings: ExecutionSettings,
    onChunk: @escaping (StreamingChunk) -> Void
) async throws {
    try await withCheckedThrowingContinuation { continuation in
        let listener = StreamingCallbackBridge(onChunk: onChunk, continuation: continuation)
        engine.runCompletionStreaming(history: history, settings: settings, listener: listener)
        _ = listener  // ensure strong ref until engine calls back
    }
}
