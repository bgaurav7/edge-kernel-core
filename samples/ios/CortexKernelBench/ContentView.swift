//
//  ContentView.swift
//  CortexKernelDemo
//
//  Root TabView. The Chat tab hosts the merged chat + tool-calling screen;
//  use the "Tools" toggle in its nav bar to enable or disable tool use.
//

import SwiftUI

// MARK: - Root TabView

struct ContentView: View {
    var body: some View {
        TabView {
            MainScreen()
                .tabItem { Label("Tests", systemImage: "checkmark.rectangle.stack") }
            ChatView()
                .tabItem { Label("Chat", systemImage: "bubble.left.and.bubble.right") }
            NavigationStack { StructuredOutputView() }
                .tabItem { Label("Structured", systemImage: "curlybraces") }
            NavigationStack { VisionView() }
                .tabItem { Label("Vision", systemImage: "eye") }
            // Note: LiteRT-LM audio executor runs on CPU only (no GPU audio path).
            // audioAccelerator is always .cpu. End-to-end verified on device is
            // pending — test with a 16 kHz mono WAV before enabling in production.
            AudioView()
                .tabItem { Label("Audio", systemImage: "waveform") }
        }
    }
}

#Preview {
    ContentView()
}
