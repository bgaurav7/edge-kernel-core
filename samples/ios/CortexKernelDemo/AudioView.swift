//
//  AudioView.swift
//  CortexKernelDemo
//
//  Audio transcription screen — chat-like bubble display.
//  - Tap the mic button → starts recording; tap again (stop icon) → sends audio.
//  - Tap the file button → opens system file picker for any audio file from storage.
//

import SwiftUI
import UniformTypeIdentifiers

struct AudioView: View {
    @StateObject private var viewModel = AudioViewModel()
    @State private var isFileImporterPresented = false

    var body: some View {
        NavigationStack {
            VStack(spacing: 0) {
                bubbleList

                Text(viewModel.status)
                    .font(.caption)
                    .foregroundStyle(.secondary)
                    .frame(maxWidth: .infinity, alignment: .leading)
                    .padding(.horizontal, 16)
                    .padding(.vertical, 4)

                bottomBar
            }
            .onAppear { viewModel.refreshStatus() }
            .navigationTitle("Audio")
            .navigationBarTitleDisplayMode(.inline)
            .toolbar {
                ToolbarItem(placement: .principal) {
                    HStack(spacing: 8) {
                        Image("Logo")
                            .resizable()
                            .scaledToFit()
                            .frame(width: 24, height: 24)
                            .foregroundStyle(Color.accentColor)
                        Text("Audio")
                            .font(.headline)
                    }
                }
            }
            .fileImporter(
                isPresented: $isFileImporterPresented,
                allowedContentTypes: [.audio]
            ) { result in
                handleFileImport(result)
            }
        }
    }

    // MARK: - Subviews

    private var bubbleList: some View {
        ScrollViewReader { proxy in
            ScrollView {
                LazyVStack(alignment: .leading, spacing: 8) {
                    if viewModel.lines.isEmpty && !viewModel.busy {
                        Text("Tap the mic to record or the attach button to select an audio file.")
                            .font(.subheadline)
                            .foregroundStyle(.secondary)
                            .multilineTextAlignment(.center)
                            .frame(maxWidth: .infinity)
                            .padding(.top, 60)
                            .id("hint")
                    }

                    ForEach(viewModel.lines) { line in
                        audioBubble(for: line)
                    }

                    if viewModel.busy {
                        HStack {
                            ProgressView()
                                .frame(width: 20, height: 20)
                            Spacer()
                        }
                        .padding(.horizontal, 16)
                        .id("spinner")
                    }

                    Color.clear.frame(height: 1).id("bottom")
                }
                .padding(.horizontal, 8)
                .padding(.top, 8)
            }
            .onChange(of: viewModel.lines.count) {
                proxy.scrollTo("bottom", anchor: .bottom)
            }
            .onChange(of: viewModel.busy) {
                proxy.scrollTo("bottom", anchor: .bottom)
            }
        }
    }

    private var bottomBar: some View {
        VStack(spacing: 0) {
            Divider()
            HStack(spacing: 0) {
                Button {
                    if viewModel.isRecording {
                        viewModel.stopRecordingAndSend()
                    } else {
                        viewModel.startRecording()
                    }
                } label: {
                    Image(systemName: viewModel.isRecording ? "stop.circle.fill" : "mic.fill")
                        .font(.system(size: 26))
                        .foregroundStyle(viewModel.isRecording ? .red : Color.accentColor)
                        .frame(width: 56, height: 56)
                }
                .disabled(viewModel.busy)

                if viewModel.isRecording {
                    Text("Recording…")
                        .font(.caption)
                        .foregroundStyle(.red)
                }

                Spacer()

                Button {
                    isFileImporterPresented = true
                } label: {
                    Image(systemName: "square.and.arrow.up")
                        .font(.system(size: 22))
                        .foregroundStyle(Color.accentColor)
                        .frame(width: 56, height: 56)
                }
                .disabled(viewModel.busy || viewModel.isRecording)
            }
            .padding(.horizontal, 8)
            .background(Color(.systemBackground))
        }
    }

    // MARK: - Bubble

    @ViewBuilder
    private func audioBubble(for line: AudioLine) -> some View {
        let isUser = line.tag == "user"
        let isError = line.tag == "error"
        HStack {
            if isUser { Spacer(minLength: 48) }
            Text(line.text)
                .font(.body)
                .padding(.horizontal, 12)
                .padding(.vertical, 8)
                .background(
                    isError ? Color.red.opacity(0.15) :
                    isUser  ? Color.blue.opacity(0.15) :
                              Color.gray.opacity(0.1)
                )
                .foregroundStyle(isError ? Color.red : Color.primary)
                .clipShape(RoundedRectangle(cornerRadius: 12))
            if !isUser { Spacer(minLength: 48) }
        }
    }

    // MARK: - File import handler

    private func handleFileImport(_ result: Result<URL, Error>) {
        switch result {
        case .success(let url):
            guard url.startAccessingSecurityScopedResource() else { return }
            let tempUrl = FileManager.default.temporaryDirectory
                .appendingPathComponent(url.lastPathComponent)
            try? FileManager.default.removeItem(at: tempUrl)
            do {
                try FileManager.default.copyItem(at: url, to: tempUrl)
                url.stopAccessingSecurityScopedResource()
                viewModel.sendAudioFile(at: tempUrl)
            } catch {
                url.stopAccessingSecurityScopedResource()
                viewModel.lines.append(AudioLine(tag: "error",
                    text: "Failed to import file: \(error.localizedDescription)"))
            }
        case .failure(let error):
            viewModel.lines.append(AudioLine(tag: "error",
                text: "Failed to open file: \(error.localizedDescription)"))
        }
    }
}

#Preview {
    AudioView()
}
