//
//  ContentView.swift
//  CortexKernelDemo
//
//  Three SwiftPM products (same as Android): CortexKernelCore (COMMON), Memory and AILiteRT (MAIN_ONLY).
//

import CortexKernelCore
import CortexKernelAiLiteRtLm
import CortexKernelMemory
import SwiftUI

struct ContentView: View {
    private let greetingLines: String = {
        let memoryClient = CortexKernelMemory.Memory(name: "Demo")
        let memoryLines = LanguageCode.allCases.map { memoryClient.greet(lang: $0) }.joined(separator: "\n")
        let kernelLine = Kernel().helloWorld()
        let litertLine = LiteRtChatCompletion().helloWorld()
        return [memoryLines, kernelLine, litertLine].joined(separator: "\n\n")
    }()

    var body: some View {
        VStack(alignment: .leading, spacing: 12) {
            Image(systemName: "globe")
                .imageScale(.large)
                .foregroundStyle(.tint)
            Text(greetingLines)
                .font(.body)
                .multilineTextAlignment(.leading)
        }
        .padding()
    }
}

#Preview {
    ContentView()
}
