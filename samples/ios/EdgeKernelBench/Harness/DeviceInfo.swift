import Darwin
import Foundation

struct DeviceInfo {

    static var manufacturer: String { "Apple" }

    // Raw sysctl machine string, e.g. "iPhone16,1" or "arm64" on simulator host.
    static var machineID: String {
        var size = 0
        sysctlbyname("hw.machine", nil, &size, nil, 0)
        var buf = [CChar](repeating: 0, count: size)
        sysctlbyname("hw.machine", &buf, &size, nil, 0)
        return String(cString: buf)
    }

    static var isSimulator: Bool {
        ProcessInfo.processInfo.environment["SIMULATOR_DEVICE_NAME"] != nil
    }

    // Human-readable model. On simulator returns "Simulator (<device name>)".
    static var model: String {
        if isSimulator {
            let name = ProcessInfo.processInfo.environment["SIMULATOR_DEVICE_NAME"] ?? "Unknown"
            return "Simulator (\(name))"
        }
        return machineID
    }

    static var osVersion: String {
        let v = ProcessInfo.processInfo.operatingSystemVersion
        let suffix = isSimulator ? " (Simulator)" : ""
        return "iOS \(v.majorVersion).\(v.minorVersion).\(v.patchVersion)\(suffix)"
    }

    // Chip name via hw.cpufamily (XNU constant), falling back to machine-id lookup.
    static var chipFamily: String {
        chipFromCpuFamily() ?? machineToChip(machineID) ?? machineID
    }

    static var cpuArch: String {
        var cputype: Int32 = 0
        var size = MemoryLayout<Int32>.size
        sysctlbyname("hw.cputype", &cputype, &size, nil, 0)
        if cputype == 0x0100000C { return "arm64" }
        if cputype == 7          { return "x86_64" }
        return "arm64"
    }

    // MARK: - Private helpers

    // Values from XNU osfmk/arm/cpuid.h — covers A7 through A18 / M1-M4.
    private static func chipFromCpuFamily() -> String? {
        var family: UInt32 = 0
        var size = MemoryLayout<UInt32>.size
        sysctlbyname("hw.cpufamily", &family, &size, nil, 0)
        switch family {
        case 0x37a09642: return "A7"
        case 0x2c91a47e: return "A8"
        case 0x92fb37c8: return "A9"
        case 0x67ceee93: return "A10"
        case 0xe45c9d5d: return "A11"
        case 0x72015621: return "A12"
        case 0x462504d2: return "A13"
        case 0x1b588bb3: return "A14 / M1"
        case 0xda33d83d: return "A15 / M2"
        case 0x8765edea: return "A16 / M3"
        case 0xfa33415e: return "A17 Pro / M4"
        case 0x6f5129ac: return "A18"
        default:         return nil
        }
    }

    // Fallback machine-id → chip table for devices where cpufamily isn't conclusive.
    private static func machineToChip(_ machine: String) -> String? {
        let table: [String: String] = [
            // iPhone 13 — A15
            "iPhone14,4": "A15", "iPhone14,5": "A15",
            "iPhone14,2": "A15", "iPhone14,3": "A15",
            // iPhone 14 — standard A15, Pro A16
            "iPhone15,4": "A15", "iPhone15,5": "A15",
            "iPhone15,2": "A16", "iPhone15,3": "A16",
            // iPhone 15 — standard A16, Pro A17 Pro
            "iPhone16,3": "A16", "iPhone16,4": "A16",
            "iPhone16,1": "A17 Pro", "iPhone16,2": "A17 Pro",
            // iPhone 16 — A18 / A18 Pro
            "iPhone17,1": "A18 Pro", "iPhone17,2": "A18 Pro",
            "iPhone17,3": "A18",     "iPhone17,4": "A18",
            // iPad Air M-series
            "iPad13,16": "M1", "iPad13,17": "M1",
            "iPad14,8":  "M2", "iPad14,9":  "M2",
            // iPad Pro M-series
            "iPad13,4": "M1", "iPad13,5": "M1", "iPad13,6": "M1", "iPad13,7": "M1",
            "iPad14,3": "M2", "iPad14,4": "M2", "iPad14,5": "M2", "iPad14,6": "M2",
            "iPad16,3": "M4", "iPad16,4": "M4", "iPad16,5": "M4", "iPad16,6": "M4",
        ]
        return table[machine]
    }

    static func toMap() -> [String: String] {
        [
            "manufacturer": manufacturer,
            "model":        model,
            "machine_id":   machineID,
            "os_version":   osVersion,
            "chip_family":  chipFamily,
            "cpu_arch":     cpuArch,
        ]
    }
}
