import Foundation

final class AppSettings {

    nonisolated(unsafe) static let shared = AppSettings()
    private init() {}

    private let defaults = UserDefaults.standard

    var timestampedReports: Bool {
        get { defaults.bool(forKey: "timestamped_reports") }
        set { defaults.set(newValue, forKey: "timestamped_reports") }
    }
}
