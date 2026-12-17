import SwiftUI

@main
struct RadeonizeApp: App {
    @StateObject private var model = AppModel()

    init() {
        // Hidden: `Radeonize --selftest-offline` checks the release built into this app, headless, and exits.
        if CommandLine.arguments.contains("--selftest-offline") { ReleaseFetcher.selfTestOffline() }
    }

    var body: some Scene {
        WindowGroup("Radeonize") {
            ContentView()
                .environmentObject(model)
                .frame(minWidth: 620, minHeight: 760)
                .task { await model.start() }
        }
        .windowResizability(.contentMinSize)
    }
}
