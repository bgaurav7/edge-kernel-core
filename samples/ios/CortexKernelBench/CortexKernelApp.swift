//
//  CortexKernelApp.swift
//  CortexKernelDemo
//
//  Created by Gaurav2 Bansal on 20/04/26.
//

import SwiftUI

@main
struct CortexKernelApp: App {
    init() {
        Task {
            await FlowRegistry.shared.registerAll()
        }
    }

    var body: some Scene {
        WindowGroup {
            ContentView()
        }
    }
}
