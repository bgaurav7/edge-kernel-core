import CortexKernelAiLiteRtLm
import CortexKernelCore
import SwiftUI

@MainActor
final class VisionViewModel: ObservableObject {

    enum State {
        case idle
        case loading
        case result(String)
        case error(String)

        var isLoading: Bool {
            if case .loading = self { return true }
            return false
        }
    }

    @Published var state: State = .idle
    @Published var selectedImage: UIImage?
    @Published var selectedModelRel: String = {
        let models = ModelPathResolver.listModels()
        return models.first ?? ModelCatalog.gemma4E2b.relativePath
    }()

    private var cachedConnector: LiteRtLmChatCompletion?

    private var modelPath: String {
        ModelPathResolver.resolve(selectedModelRel)
    }

    func setModel(_ rel: String) {
        guard rel != selectedModelRel else { return }
        cachedConnector = nil
        selectedModelRel = rel
    }

    func analyseImage(_ image: UIImage, prompt: String) {
        selectedImage = image
        state = .loading

        guard let jpegData = image.jpegData(compressionQuality: 0.8) else {
            state = .error("Failed to encode image as JPEG")
            return
        }

        Task.detached { [weak self, modelPath = self.modelPath] in
            guard let self else { return }

            let history = [
                ChatMessage(
                    role: .user,
                    parts: [
                        ContentPart(type: .text, text: prompt, metadata: [:]),
                        ContentPart(type: .image, imageBytes: jpegData.map { Int8(bitPattern: $0) },
                                    metadata: [:])
                    ],
                    toolResults: [],
                    metadata: [:]
                )
            ]
            let result = await self.runInference(history: history, modelPath: modelPath)
            await MainActor.run { self.state = result }
        }
    }

    func analyseImageFromPath(_ path: String, prompt: String) {
        state = .loading

        Task.detached { [weak self, modelPath = self.modelPath] in
            guard let self else { return }

            let history = [
                ChatMessage(
                    role: .user,
                    parts: [
                        ContentPart(type: .text, text: prompt, metadata: [:]),
                        ContentPart(type: .image, imageUrl: path, metadata: [:])
                    ],
                    toolResults: [],
                    metadata: [:]
                )
            ]
            let result = await self.runInference(history: history, modelPath: modelPath)
            await MainActor.run { self.state = result }
        }
    }

    private func runInference(history: [ChatMessage], modelPath: String) async -> State {
        if cachedConnector == nil {
            let settings = LiteRtLmSettings(
                modelPath: modelPath,
                accelerator: .auto,
                numThreads: 4,
                enableVision: true,
                enableAudio: false,
                visionAccelerator: .gpu,
                audioAccelerator: .cpu,
                allowFallback: true,
                waitTimeoutSeconds: 120,
                maxBatchSize: 1,
                normalizeEmbeddings: true,
                historyOverflowPolicy: .stop)
            cachedConnector = LiteRtLmChatCompletion(modelId: modelPath, settings: settings)
        }
        guard let connector = cachedConnector else {
            return .error("Failed to create connector")
        }

        let info = connector.fetchModelInfo()
        guard info.attributes["visionAvailable"] == "true" else {
            return .error("Vision not available on this device — GPU backend failed or model lacks vision weights.")
        }

        let result = connector.runCompletion(
            history: history,
            settings: ExecutionSettings(
                temperature: 0.2, maxTokens: 512, topP: 0.95,
                stopSequences: [], candidateCount: 1,
                tools: [], toolChoice: nil, constrainedDecoding: nil))
        switch result.finishReason {
        case .stop:
            return .result(result.text)
        default:
            return .error(result.metadata["error"] ?? "Inference failed")
        }
    }
}
