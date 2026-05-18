//
//  ChatView.swift
//  CortexKernelDemo
//
//  Merged Chat + Tool-calling + Audio screen.
//  - Tap the text field → Send button appears for text input.
//  - Tap the mic → starts audio recording; tap again (stop icon) → sends audio.
//  - Toggle "Tools" in the nav bar to enable/disable the weather tool.
//

import PhotosUI
import SwiftUI

struct ChatView: View {
    @StateObject private var viewModel = ChatViewModel()
    @State private var input = ""
    @FocusState private var isFieldFocused: Bool
    @State private var selectedPhotoItem: PhotosPickerItem?
    @State private var selectedImage: UIImage?

    var body: some View {
        NavigationStack {
            VStack(alignment: .leading, spacing: 10) {
                ScrollViewReader { proxy in
                    ScrollView {
                        LazyVStack(alignment: .leading, spacing: 8) {
                            ForEach(viewModel.lines) { line in
                                lineView(for: line)
                            }

                            // Live streaming bubble — visible while the assistant is generating.
                            if let streaming = viewModel.streamingText {
                                HStack {
                                    markdownText(streaming + "▌")
                                        .font(.body)
                                        .padding(.horizontal, 12)
                                        .padding(.vertical, 8)
                                        .background(Color.gray.opacity(0.1))
                                        .clipShape(RoundedRectangle(cornerRadius: 12))
                                    Spacer()
                                }
                                .id("streaming")
                            }

                            Color.clear.frame(height: 1).id("bottom")
                        }
                        .padding(.horizontal, 4)
                    }
                    // Scroll to bottom when a new line is committed.
                    .onChange(of: viewModel.lines.count) {
                        proxy.scrollTo("bottom", anchor: .bottom)
                    }
                    // Scroll to bottom when streaming starts (stays pinned until done).
                    .onChange(of: viewModel.streamingText == nil) {
                        proxy.scrollTo("bottom", anchor: .bottom)
                    }
                }

                Text(viewModel.status)
                    .font(.caption)
                    .foregroundStyle(.secondary)

                if let notice = viewModel.truncationNotice {
                    Text(notice)
                        .font(.caption2)
                        .foregroundStyle(.orange)
                }

                // Thumbnail preview with dismiss button.
                if let img = selectedImage {
                    ZStack(alignment: .topTrailing) {
                        Image(uiImage: img)
                            .resizable()
                            .scaledToFill()
                            .frame(width: 90, height: 70)
                            .clipShape(RoundedRectangle(cornerRadius: 8))
                        Button {
                            selectedImage = nil
                            selectedPhotoItem = nil
                        } label: {
                            Image(systemName: "xmark.circle.fill")
                                .font(.system(size: 16))
                                .foregroundStyle(.white, Color.black.opacity(0.6))
                        }
                        .padding(2)
                    }
                }

                HStack(alignment: .bottom) {
                    // Attach image from gallery.
                    PhotosPicker(selection: $selectedPhotoItem, matching: .images) {
                        Image(systemName: "photo.badge.plus")
                            .font(.title2)
                            .foregroundStyle(selectedImage != nil ? Color.accentColor : Color.secondary)
                    }
                    .disabled(viewModel.busy || viewModel.isRecording)
                    .onChange(of: selectedPhotoItem) { item in
                        Task {
                            guard let data = try? await item?.loadTransferable(type: Data.self),
                                  let img = UIImage(data: data) else { return }
                            await MainActor.run { selectedImage = img }
                        }
                    }

                    TextField(
                        viewModel.toolsEnabled ? "Ask about weather…" : "Ask anything…",
                        text: $input,
                        axis: .vertical
                    )
                    .textFieldStyle(.roundedBorder)
                    .lineLimit(1...4)
                    .focused($isFieldFocused)
                    .disabled(viewModel.busy || viewModel.isRecording)

                    if viewModel.busy {
                        Button("Stop") {
                            viewModel.stopGeneration()
                        }
                    } else if isFieldFocused || !input.isEmpty || selectedImage != nil {
                        Button("Send") {
                            let text = input.trimmingCharacters(in: .whitespacesAndNewlines)
                            let img = selectedImage
                            input = ""
                            selectedImage = nil
                            selectedPhotoItem = nil
                            isFieldFocused = false
                            viewModel.send(text, image: img)
                        }
                        .disabled(
                            input.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty && selectedImage == nil
                        )
                    } else {
                        Button {
                            if viewModel.isRecording {
                                viewModel.stopRecordingAndSend()
                            } else {
                                viewModel.startRecording()
                            }
                        } label: {
                            Image(systemName: viewModel.isRecording ? "stop.circle.fill" : "mic.fill")
                                .font(.title2)
                                .foregroundStyle(viewModel.isRecording ? .red : .accentColor)
                        }
                        .disabled(viewModel.busy)
                    }
                }
            }
            .padding()
            .onAppear { viewModel.refreshStatus() }
            .navigationTitle("Chat")
            .navigationBarTitleDisplayMode(.inline)
            .toolbar {
                ToolbarItem(placement: .principal) {
                    HStack(spacing: 8) {
                        Image("Logo")
                            .resizable()
                            .scaledToFit()
                            .frame(width: 24, height: 24)
                            .foregroundStyle(Color.accentColor)
                        Text("Chat")
                            .font(.headline)
                    }
                }
                ToolbarItem(placement: .topBarTrailing) {
                    HStack(spacing: 6) {
                        Text("Think")
                            .font(.subheadline)
                            .foregroundStyle(viewModel.thinkingEnabled ? Color.purple : .secondary)
                        Toggle("Think", isOn: $viewModel.thinkingEnabled)
                            .labelsHidden()
                            .disabled(viewModel.busy)
                        Divider().frame(height: 20)
                        Text("Tools")
                            .font(.subheadline)
                            .foregroundStyle(viewModel.toolsEnabled ? .primary : .secondary)
                        Toggle("Tools", isOn: $viewModel.toolsEnabled)
                            .labelsHidden()
                            .disabled(viewModel.busy)
                    }
                }
            }
        }
    }

    @ViewBuilder
    private func lineView(for line: ChatLine) -> some View {
        switch line.tag {
        case "user":
            HStack {
                Spacer()
                VStack(alignment: .leading, spacing: 4) {
                    if let img = line.image {
                        Image(uiImage: img)
                            .resizable()
                            .scaledToFill()
                            .frame(maxWidth: 220, maxHeight: 160)
                            .clipShape(RoundedRectangle(cornerRadius: 8))
                    }
                    if !line.text.isEmpty {
                        Text(line.text).font(.body)
                    }
                }
                .padding(.horizontal, 12)
                .padding(.vertical, 8)
                .background(Color.blue.opacity(0.15))
                .clipShape(RoundedRectangle(cornerRadius: 12))
            }
        case "assistant":
            VStack(alignment: .leading, spacing: 2) {
                HStack {
                    markdownText(line.text)
                        .font(.body)
                        .padding(.horizontal, 12)
                        .padding(.vertical, 8)
                        .background(Color.gray.opacity(0.1))
                        .clipShape(RoundedRectangle(cornerRadius: 12))
                    Spacer()
                }
                if !line.metrics.isEmpty {
                    Text(line.metrics)
                        .font(.caption2)
                        .foregroundStyle(.secondary)
                        .fontDesign(.monospaced)
                        .padding(.leading, 4)
                }
            }
        case "thinking":
            ThinkingBubble(text: line.text)
        case "tool_call":
            Text("→ Calling \(line.text)")
                .font(.caption)
                .foregroundStyle(Color(red: 0.937, green: 0.624, blue: 0.153))
                .padding(.horizontal, 4)
        case "tool_result":
            Text("← Result: \(line.text)")
                .font(.caption)
                .foregroundStyle(Color(red: 0.388, green: 0.600, blue: 0.133))
                .padding(.horizontal, 4)
        default:
            Text("Error: \(line.text)")
                .font(.caption)
                .foregroundStyle(.red)
                .padding(.horizontal, 4)
        }
    }

    @ViewBuilder
    private func markdownText(_ raw: String) -> some View {
        if let attributed = try? AttributedString(
            markdown: raw,
            options: AttributedString.MarkdownParsingOptions(
                interpretedSyntax: .inlineOnlyPreservingWhitespace
            )
        ) {
            Text(attributed)
        } else {
            Text(raw)
        }
    }
}

private struct ThinkingBubble: View {
    let text: String
    @State private var expanded = false

    var body: some View {
        VStack(alignment: .leading, spacing: 4) {
            Button {
                withAnimation(.easeInOut(duration: 0.2)) { expanded.toggle() }
            } label: {
                HStack(spacing: 4) {
                    Image(systemName: "brain")
                        .font(.caption2)
                    Text("Thinking…")
                        .font(.caption)
                        .italic()
                    Spacer()
                    Image(systemName: expanded ? "chevron.up" : "chevron.down")
                        .font(.caption2)
                }
                .foregroundStyle(Color.purple.opacity(0.8))
            }
            .buttonStyle(.plain)

            if expanded {
                Text(text)
                    .font(.caption)
                    .italic()
                    .foregroundStyle(.secondary)
                    .fixedSize(horizontal: false, vertical: true)
            }
        }
        .padding(.horizontal, 10)
        .padding(.vertical, 6)
        .background(Color.purple.opacity(0.06))
        .clipShape(RoundedRectangle(cornerRadius: 8))
    }
}

#Preview {
    ChatView()
}
