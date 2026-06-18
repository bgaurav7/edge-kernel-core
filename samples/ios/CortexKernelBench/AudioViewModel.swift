//
//  AudioViewModel.swift
//  CortexKernelDemo
//
//  ViewModel for the Audio transcription screen.
//  Threading: runCompletion is blocking — called on a background Task so the
//  MainActor is never blocked. All UI mutations are dispatched to MainActor.
//

@preconcurrency import CortexKernelAiLiteRtLm
@preconcurrency import CortexKernelCore
import AVFoundation
import Foundation

private let kAudioModelRelativePath = "litertlm/gemma-4-E2B-it.litertlm"

// MARK: - Display line

struct AudioLine: Identifiable {
    let id = UUID()
    let tag: String    // "user" | "assistant" | "error"
    let text: String
}

// MARK: - ViewModel

final class AudioViewModel: ObservableObject, @unchecked Sendable {
    @Published var lines: [AudioLine] = []
    @Published var status: String = ""
    @Published var busy: Bool = false
    @Published var isRecording: Bool = false

    private var audioRecorder: AVAudioRecorder?
    private var recorderDelegate: AudioRecorderDelegate?

    private var cachedConnector: LiteRtLmChatCompletion?

    private var modelPath: String {
        let doc = FileManager.default.urls(for: .documentDirectory, in: .userDomainMask).first!
        return doc.appendingPathComponent(kAudioModelRelativePath).path
    }

    // MARK: - Lifecycle

    func refreshStatus() {
        status = FileManager.default.fileExists(atPath: modelPath)
            ? "Ready."
            : "Model missing at \(modelPath). Run `make download-model`, then `make dev i`."
    }

    // MARK: - Mic recording

    func startRecording() {
        AVAudioSession.sharedInstance().requestRecordPermission { [weak self] granted in
            guard granted, let self else { return }
            DispatchQueue.main.async { self.doStartRecording() }
        }
    }

    private func doStartRecording() {
        let url = FileManager.default.temporaryDirectory
            .appendingPathComponent("ck_audio_input.wav")
        // LiteRT-LM requires 16 kHz mono PCM WAV. kAudioFormatLinearPCM with .wav
        // extension makes AVAudioRecorder produce a valid RIFF/WAV file directly.
        let settings: [String: Any] = [
            AVFormatIDKey: Int(kAudioFormatLinearPCM),
            AVSampleRateKey: 16000.0,
            AVNumberOfChannelsKey: 1,
            AVLinearPCMBitDepthKey: 16,
            AVLinearPCMIsFloatKey: false,
            AVLinearPCMIsBigEndianKey: false,
            AVLinearPCMIsNonInterleaved: false
        ]
        do {
            let session = AVAudioSession.sharedInstance()
            try session.setCategory(.record, mode: .default)
            try session.setActive(true)
            let recorder = try AVAudioRecorder(url: url, settings: settings)
            let delegate = AudioRecorderDelegate { [weak self] recordedURL, success in
                Task { @MainActor [weak self] in
                    self?.didFinishRecording(url: recordedURL, success: success)
                }
            }
            recorder.delegate = delegate
            recorderDelegate = delegate
            audioRecorder = recorder
            recorder.record()
            isRecording = true
            status = "Recording… tap mic to stop"
        } catch {
            status = "Mic error: \(error.localizedDescription)"
        }
    }

    func stopRecordingAndSend() {
        guard let recorder = audioRecorder else { return }
        recorder.stop()
        isRecording = false
        audioRecorder = nil
    }

    private func didFinishRecording(url: URL, success: Bool) {
        recorderDelegate = nil
        guard success else { status = "Recording failed"; return }
        guard FileManager.default.fileExists(atPath: url.path) else {
            status = "Audio file not found"
            return
        }
        lines.append(AudioLine(tag: "user", text: "[Audio input]"))
        dispatch(audioPath: url.path)
    }

    // MARK: - File import

    func sendAudioFile(at url: URL) {
        lines.append(AudioLine(tag: "user", text: "[Audio file: \(url.lastPathComponent)]"))
        dispatch(audioPath: url.path)
    }

    // MARK: - Inference

    private func dispatch(audioPath: String) {
        guard !busy else { return }
        guard FileManager.default.fileExists(atPath: modelPath) else { refreshStatus(); return }

        let modelPath = self.modelPath
        if cachedConnector == nil {
            let settings = AiSettings(
                modelPath: modelPath,
                accelerator: .auto,
                numThreads: 4,
                enableVision: false,
                enableAudio: true,
                visionAccelerator: .gpu,
                audioAccelerator: .cpu,
                allowFallback: true,
                waitTimeoutSeconds: 120,
                maxBatchSize: 1,
                normalizeEmbeddings: true,
                historyOverflowPolicy: .stop
            )
            cachedConnector = LiteRtLm.makeChatCompletion(modelPath: modelPath, settings: settings) as! LiteRtLmChatCompletion
        }
        let connector = cachedConnector!

        busy = true
        status = "Transcribing… (audio runs on CPU — may be slow on device)"

        Task.detached(priority: .userInitiated) { [weak self] in
            guard let self else { return }

            let info = connector.fetchModelInfo()
            guard info.attributes[MetadataKeys.audioAvailable] == MetadataValues.valueTrue else {
                await MainActor.run {
                    self.lines.append(AudioLine(
                        tag: "error",
                        text: "Model does not support audio. Use a model with audio weights (e.g. Gemma 3n)."
                    ))
                    self.busy = false
                    self.status = "Audio not available with current model."
                }
                return
            }

            let wavURL = URL(fileURLWithPath: audioPath)
            guard let wavData = try? Data(contentsOf: wavURL) else {
                await MainActor.run {
                    self.lines.append(AudioLine(tag: "error", text: "Failed to read audio file"))
                    self.busy = false
                    self.status = "Audio read failed"
                }
                return
            }
            let userMsg = ChatMessage(
                role: .user,
                parts: [
                    MediaContentParts.fromText("Transcribe the following audio:"),
                    MediaContentParts.fromAudioBytes(wavData),
                ],
                toolResults: [],
                metadata: [:]
            )
            let exec = ExecutionSettings(
                temperature: 0.2,
                maxTokens: 512,
                topP: 0.95,
                stopSequences: [],
                candidateCount: 1,
                tools: [],
                toolChoice: nil,
                constrainedDecoding: nil
            )

            let result = connector.runCompletion(history: [userMsg], settings: exec)

            await MainActor.run {
                switch result.finishReason {
                case .stop:
                    let text = result.text.isEmpty ? "(empty response)" : result.text
                    self.lines.append(AudioLine(tag: "assistant", text: text))
                default:
                    let errText = result.metadata[MetadataKeys.error] ?? "Transcription failed"
                    self.lines.append(AudioLine(tag: "error", text: errText))
                }
                self.busy = false
                self.refreshStatus()
            }
        }
    }
}

// MARK: - AVAudioRecorderDelegate bridge (NSObject required by ObjC protocol)

private final class AudioRecorderDelegate: NSObject, AVAudioRecorderDelegate {
    private let handler: @Sendable (URL, Bool) -> Void
    init(_ handler: @escaping @Sendable (URL, Bool) -> Void) { self.handler = handler }
    func audioRecorderDidFinishRecording(_ recorder: AVAudioRecorder, successfully flag: Bool) {
        handler(recorder.url, flag)
    }
}
