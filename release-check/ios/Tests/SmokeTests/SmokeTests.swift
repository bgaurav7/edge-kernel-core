import EdgeKernelAIKit
import Foundation
import Testing

private let modelPath = ProcessInfo.processInfo.environment["EDGEKERNEL_SMOKE_MODEL"] ?? ""

private final class Collector: StreamingCallback, @unchecked Sendable {
    let firstChunk = DispatchSemaphore(value: 0)
    let finished = DispatchSemaphore(value: 0)
    private let lock = NSLock()
    private var received = 0
    private var failure: String?
    var chunks: Int { lock.withLock { received } }
    /// The error that ended the stream; nil when it completed normally.
    var error: String? { lock.withLock { failure } }

    func onChunk(chunk: StreamingChunk) {
        let first = lock.withLock { received += 1; return received == 1 }
        if first { firstChunk.signal() }
    }
    func onComplete(usage: TokenUsage?) { finished.signal() }
    func onError(message: String) {
        lock.withLock { failure = message }
        finished.signal()
    }
}

private func user(_ text: String) -> [ChatMessage] {
    [ChatMessage(role: .user, parts: [ContentPart(type: .text, text: text)], toolResults: [], metadata: [:])]
}

private func execution(maxTokens: Int32) -> ExecutionSettings {
    ExecutionSettings(
        temperature: 0.2, maxTokens: maxTokens, topP: 0.95, stopSequences: [], candidateCount: 1,
        tools: [], toolChoice: nil, constrainedDecoding: nil, enableThinking: false)
}

// Load, generate, cancel, close, against the published package and a real model.
@Test("smoke: load, generate, cancel, close", .enabled(if: !modelPath.isEmpty), .timeLimit(.minutes(15)))
func smoke() throws {
    #expect(FileManager.default.fileExists(atPath: modelPath))
    let runtime = EdgeKernelRuntime.getRuntime()
    let baseline = runtime.getActiveSessionCount()
    let session = runtime.createSession(modelPath: modelPath, options: SessionOptions())

    var settings = AiSettings(modelPath: modelPath)
    settings.accelerator = .cpu
    settings.waitTimeoutSeconds = 600
    let chat = LiteRtLm.makeChatCompletion(session: session, settings: settings)

    let answer = try chat.runCompletion(history: user("Say hello."), settings: execution(maxTokens: 32))
    print("SMOKE answer: \(answer.text)")
    #expect(!answer.text.isEmpty)

    let collector = Collector()
    chat.runCompletionStreaming(
        history: user("Count from 1 to 500, one number per line."),
        settings: execution(maxTokens: 1024), listener: collector)
    #expect(collector.firstChunk.wait(timeout: .now() + 300) == .success)
    session.cancel()
    #expect(collector.finished.wait(timeout: .now() + 60) == .success)
    // A stream that completed or failed on its own would prove nothing about cancel.
    #expect(collector.error == "streaming cancelled")
    print("SMOKE chunks before the stream ended: \(collector.chunks)")

    session.close()
    #expect(runtime.getActiveSessionCount() == baseline)
}
