@preconcurrency import CortexKernelAiLiteRtLm
@preconcurrency import CortexKernelCore
import Foundation

final class StreamingListenerBridge: StreamingListener, @unchecked Sendable {
    private let onChunkCb: (StreamChunk) -> Void
    private let continuation: CheckedContinuation<Void, Error>

    init(onChunk: @escaping (StreamChunk) -> Void, continuation: CheckedContinuation<Void, Error>) {
        self.onChunkCb    = onChunk
        self.continuation = continuation
    }

    func onChunk(chunk: StreamChunk) { onChunkCb(chunk) }

    func onComplete(usage: TokenUsage?) { continuation.resume() }

    func onError(message: String) {
        continuation.resume(throwing: NSError(
            domain: "StreamingListenerBridge",
            code: -1,
            userInfo: [NSLocalizedDescriptionKey: message]
        ))
    }
}

func runStreamingAsync(
    engine: LiteRtLmChatCompletion,
    history: [ChatMessage],
    settings: ExecutionSettings,
    onChunk: @escaping (StreamChunk) -> Void
) async throws {
    try await withCheckedThrowingContinuation { continuation in
        let listener = StreamingListenerBridge(onChunk: onChunk, continuation: continuation)
        engine.runCompletionStreaming(history: history, settings: settings, listener: listener)
        _ = listener  // ensure strong ref until engine calls back
    }
}
