import PhotosUI
import SwiftUI

struct VisionView: View {
    @StateObject private var viewModel = VisionViewModel()
    @State private var photoPickerItem: PhotosPickerItem?
    @State private var prompt = "Describe what you see in this image."

    var body: some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 16) {
                Text("Vision Demo")
                    .font(.headline)
                Text("Select an image and ask the model about it.")
                    .font(.caption)
                    .foregroundStyle(.secondary)

                // Model selector
                HStack(spacing: 4) {
                    Text("Model:")
                        .font(.caption)
                        .foregroundStyle(.secondary)
                    let models = ModelPathResolver.listModels()
                    Picker("Model", selection: Binding(
                        get: { viewModel.selectedModelRel },
                        set: { viewModel.setModel($0) }
                    )) {
                        ForEach(models, id: \.self) { m in
                            Text(m.components(separatedBy: "/").last?
                                    .replacingOccurrences(of: ".litertlm", with: "") ?? m)
                                .tag(m)
                        }
                    }
                    .pickerStyle(.menu)
                    .disabled(viewModel.state.isLoading)
                }

                // Image picker area
                PhotosPicker(selection: $photoPickerItem, matching: .images) {
                    ZStack {
                        RoundedRectangle(cornerRadius: 12)
                            .stroke(Color.secondary, lineWidth: 1)
                            .frame(height: 220)
                        if let img = viewModel.selectedImage {
                            Image(uiImage: img)
                                .resizable()
                                .scaledToFill()
                                .frame(height: 220)
                                .clipShape(RoundedRectangle(cornerRadius: 12))
                        } else {
                            VStack(spacing: 8) {
                                Image(systemName: "photo.badge.plus")
                                    .font(.system(size: 44))
                                    .foregroundStyle(.secondary)
                                Text("Tap to select image")
                                    .foregroundStyle(.secondary)
                            }
                        }
                    }
                }
                .onChange(of: photoPickerItem) { item in
                    Task {
                        guard let data = try? await item?.loadTransferable(type: Data.self),
                              let uiImage = UIImage(data: data) else { return }
                        await MainActor.run {
                            viewModel.selectedImage = uiImage
                        }
                    }
                }
                .disabled(viewModel.state.isLoading)

                TextField("Prompt", text: $prompt, axis: .vertical)
                    .textFieldStyle(.roundedBorder)
                    .lineLimit(2...4)
                    .disabled(viewModel.state.isLoading)

                Button {
                    if let img = viewModel.selectedImage {
                        viewModel.analyseImage(img, prompt: prompt)
                    }
                } label: {
                    HStack {
                        if viewModel.state.isLoading {
                            ProgressView().frame(width: 16, height: 16)
                        }
                        Text(viewModel.state.isLoading ? "Analysing…" : "Analyse Image")
                    }
                    .frame(maxWidth: .infinity)
                }
                .buttonStyle(.borderedProminent)
                .disabled(viewModel.selectedImage == nil || viewModel.state.isLoading)

                switch viewModel.state {
                case .result(let text):
                    VStack(alignment: .leading, spacing: 4) {
                        Text("Response:").font(.caption).foregroundStyle(.secondary)
                        Text(text)
                            .padding()
                            .background(Color.secondary.opacity(0.08))
                            .clipShape(RoundedRectangle(cornerRadius: 8))
                    }
                case .error(let msg):
                    Text("Error: \(msg)").foregroundStyle(.red).font(.caption)
                default:
                    EmptyView()
                }
            }
            .padding()
        }
        .navigationTitle("Vision")
        .navigationBarTitleDisplayMode(.inline)
        .toolbar {
            ToolbarItem(placement: .principal) {
                HStack(spacing: 8) {
                    Image("Logo")
                        .resizable()
                        .scaledToFit()
                        .frame(width: 24, height: 24)
                        .foregroundStyle(Color.accentColor)
                    Text("Vision")
                        .font(.headline)
                }
            }
        }
    }
}

#Preview {
    NavigationStack { VisionView() }
}
