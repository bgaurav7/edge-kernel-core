//
//  ContentView.swift
//  CortexKernel
//
//  Created by Gaurav2 Bansal on 20/04/26.
//

import CortexKernel
import SwiftUI

struct ContentView: View {
    private let greetingLines: String = {
        let greeter = Greeter(name: "Demo")
        return LanguageCode.allCases.map { greeter.greet(lang: $0) }.joined(separator: "\n")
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
