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
            ToolCallingView()
                .tabItem { Label("Chat", systemImage: "bubble.left.and.bubble.right") }
            NavigationStack { StructuredOutputView() }
                .tabItem { Label("Structured", systemImage: "curlybraces") }
            NavigationStack { VisionView() }
                .tabItem { Label("Vision", systemImage: "eye") }
        }
    }
}

#Preview {
    ContentView()
}
