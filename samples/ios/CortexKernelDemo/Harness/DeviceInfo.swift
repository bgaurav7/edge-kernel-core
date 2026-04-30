import Darwin
import Foundation

struct DeviceInfo {

    static var manufacturer: String { "Apple" }

    static var model: String {
        var size = 0
        sysctlbyname("hw.machine", nil, &size, nil, 0)
        var machine = [CChar](repeating: 0, count: size)
        sysctlbyname("hw.machine", &machine, &size, nil, 0)
        return String(cString: machine)
    }

    static var osVersion: String {
        let v = ProcessInfo.processInfo.operatingSystemVersion
        return "iOS \(v.majorVersion).\(v.minorVersion).\(v.patchVersion)"
    }

    static var chipFamily: String {
        let machine = model
        if machine.hasPrefix("iPhone") {
            let parts = machine.dropFirst(6).split(separator: ",")
            if let major = parts.first.flatMap({ Int($0) }) {
                switch major {
                case 14...: return "A15"
                case 13:    return "A14"
                case 12:    return "A13"
                default:    return machine
                }
            }
        }
        return machine
    }

    static func toMap() -> [String: String] {
        [
            "manufacturer": manufacturer,
            "model":        model,
            "os_version":   osVersion,
            "soc_model":    chipFamily
        ]
    }
}
