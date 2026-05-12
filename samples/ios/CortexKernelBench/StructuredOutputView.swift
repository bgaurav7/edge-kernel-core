//
//  StructuredOutputView.swift
//  CortexKernelDemo
//
//  UI for the constrained decoding demo. Pick a JSON Schema preset, optionally
//  customise the prompt, hit Run — the model is forced to emit conformant JSON.
//

import SwiftUI

struct StructuredOutputView: View {
    @StateObject private var viewModel = StructuredOutputViewModel()
    @State private var selectedIndex: Int = 0
    @State private var prompt: String = kSchemaPresets[0].examplePrompt

    private var preset: SchemaPreset { kSchemaPresets[selectedIndex] }

    var body: some View {
        VStack(alignment: .leading, spacing: 12) {

            // Schema picker
            Text("JSON Schema Preset").font(.caption).foregroundStyle(.secondary)
            Picker("Schema", selection: $selectedIndex) {
                ForEach(kSchemaPresets.indices, id: \.self) { i in
                    Text(kSchemaPresets[i].name).tag(i)
                }
            }
            .pickerStyle(.segmented)
            .onChange(of: selectedIndex) { _ in
                prompt = kSchemaPresets[selectedIndex].examplePrompt
            }

            // Active schema display
            Text("Schema").font(.caption).foregroundStyle(.secondary)
            Text(preset.schema)
                .font(.system(.caption, design: .monospaced))
                .padding(6)
                .background(Color(.secondarySystemBackground))
                .cornerRadius(6)
                .textSelection(.enabled)

            // Prompt input
            Text("Prompt").font(.caption).foregroundStyle(.secondary)
            TextEditor(text: $prompt)
                .font(.body)
                .frame(height: 72)
                .padding(4)
                .overlay(RoundedRectangle(cornerRadius: 6).stroke(Color.secondary.opacity(0.4)))
                .disabled(viewModel.busy)

            // Run buttons
            HStack(spacing: 12) {
                Button(viewModel.busy ? "Running…" : "Run Constrained Inference") {
                    viewModel.run(prompt: prompt, schema: preset.schema)
                }
                .buttonStyle(.borderedProminent)
                .disabled(viewModel.busy || prompt.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty)

                Button(viewModel.testRunning ? "Testing…" : "Run All Tests") {
                    viewModel.runTests()
                }
                .buttonStyle(.bordered)
                .disabled(viewModel.busy || viewModel.testRunning)
            }

            Divider()

            // Output
            Text("Output (constrained JSON)").font(.caption).foregroundStyle(.secondary)
            ScrollView {
                Text(viewModel.output.isEmpty ? "Output will appear here." : viewModel.output)
                    .font(.system(.body, design: .monospaced))
                    .frame(maxWidth: .infinity, alignment: .leading)
                    .textSelection(.enabled)
            }
            .frame(minHeight: 80)
            .padding(6)
            .background(Color(.secondarySystemBackground))
            .cornerRadius(6)

            // Test Results
            if !viewModel.testOutput.isEmpty {
                Divider()

                Text("Test Results").font(.caption).foregroundStyle(.secondary)
                ScrollView {
                    Text(viewModel.testOutput)
                        .font(.system(.body, design: .monospaced))
                        .frame(maxWidth: .infinity, alignment: .leading)
                        .textSelection(.enabled)
                }
                .frame(minHeight: 120)
                .padding(6)
                .background(Color(.secondarySystemBackground))
                .cornerRadius(6)
            }

            // Status
            Text(viewModel.status)
                .font(.caption)
                .foregroundStyle(.secondary)

            Spacer()
        }
        .padding()
        .onAppear { viewModel.refreshStatus() }
        .navigationTitle("Structured Output")
        .navigationBarTitleDisplayMode(.inline)
        .toolbar {
            ToolbarItem(placement: .principal) {
                HStack(spacing: 8) {
                    Image("Logo")
                        .resizable()
                        .scaledToFit()
                        .frame(width: 24, height: 24)
                        .foregroundStyle(Color.accentColor)
                    Text("Structured Output")
                        .font(.headline)
                }
            }
        }
    }
}

#Preview {
    StructuredOutputView()
}
