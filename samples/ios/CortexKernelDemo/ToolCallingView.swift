//
//  ToolCallingView.swift
//  CortexKernelDemo
//
//  Merged Chat + Tool-calling screen. Toggle "Tools" in the nav bar to
//  enable or disable the weather tool for the current conversation.
//

import SwiftUI

struct ToolCallingView: View {
    @StateObject private var viewModel = ToolCallingViewModel()
    @State private var input = ""

    var body: some View {
        NavigationStack {
            VStack(alignment: .leading, spacing: 10) {
                ScrollViewReader { proxy in
                    ScrollView {
                        LazyVStack(alignment: .leading, spacing: 8) {
                            ForEach(viewModel.lines) { line in
                                lineView(for: line)
                            }
                            Color.clear.frame(height: 1).id("bottom")
                        }
                        .padding(.horizontal, 4)
                    }
                    .onChange(of: viewModel.lines.count) {
                        proxy.scrollTo("bottom", anchor: .bottom)
                    }
                }

                Text(viewModel.status)
                    .font(.caption)
                    .foregroundStyle(.secondary)

                HStack(alignment: .bottom) {
                    TextField(
                        viewModel.toolsEnabled ? "Ask about weather…" : "Ask anything…",
                        text: $input,
                        axis: .vertical
                    )
                    .textFieldStyle(.roundedBorder)
                    .lineLimit(1...4)
                    .disabled(viewModel.busy)
                    Button(viewModel.busy ? "…" : "Send") {
                        let text = input.trimmingCharacters(in: .whitespacesAndNewlines)
                        input = ""
                        viewModel.send(text)
                    }
                    .disabled(viewModel.busy || input.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty)
                }
            }
            .padding()
            .onAppear { viewModel.refreshStatus() }
            .navigationTitle("Chat")
            .navigationBarTitleDisplayMode(.large)
            .toolbar {
                ToolbarItem(placement: .topBarTrailing) {
                    HStack(spacing: 6) {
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
    private func lineView(for line: ToolLine) -> some View {
        switch line.tag {
        case "user":
            HStack {
                Spacer()
                Text(line.text)
                    .padding(8)
                    .background(Color.blue.opacity(0.15))
                    .clipShape(RoundedRectangle(cornerRadius: 6))
            }
        case "assistant":
            HStack {
                Text(line.text)
                    .padding(8)
                    .background(Color.gray.opacity(0.1))
                    .clipShape(RoundedRectangle(cornerRadius: 6))
                Spacer()
            }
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
                .foregroundStyle(.red)
                .padding(.horizontal, 4)
        }
    }
}

#Preview {
    ToolCallingView()
}
