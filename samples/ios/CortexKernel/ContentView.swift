//
//  ContentView.swift
//  CortexKernel
//
//  Three SwiftPM products (same as Android): CortexKernel (main / full Gluecodium COMMON),
//  then Greeter and ConnectorsLiteRT (MAIN_ONLY satellites). Import order: base first.
//

import CortexKernel
import CortexKernelConnectorsLiteRT
import CortexKernelGreeter
import SwiftUI

struct ContentView: View {
    private let greetingLines: String = {
        let greeter = Greeter(name: "Demo")
        let greeterLines = LanguageCode.allCases.map { greeter.greet(lang: $0) }.joined(separator: "\n")
        let kernelLine = Kernel().helloWorld()
        let litertLine = LiteRTConnector().helloWorld()
        return [greeterLines, kernelLine, litertLine].joined(separator: "\n\n")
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
