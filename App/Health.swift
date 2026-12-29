import Foundation

enum Instrument: Int, CaseIterable {
    case battery = 2, gps, alignment

    var title: String {
        switch self {
        case .battery: return "Battery"
        case .gps: return "GNSS"
        case .alignment: return "EKF alignment"
        }
    }

    func accepts(_ name: String, _ schema: String) -> Bool {
        let topic = name.split(separator:"/").last.map(String.init) ?? ""
        func matches(_ base: String) -> Bool {
            if topic == base { return true }
            let suffix = topic.dropFirst(base.count+2)
            return topic.hasPrefix(base+"_v") && !suffix.isEmpty && suffix.allSatisfy { $0.isNumber }
        }
        switch self {
        case .battery: return matches("battery_status") && schema == "BatteryStatus"
        case .gps:
            return (matches("vehicle_gps_position") && schema == "SensorGps") ||
                   (matches("vehicle_gnss") && schema == "VehicleGnss")
        case .alignment: return matches("estimator_status_flags") && schema == "EstimatorStatusFlags"
        }
    }
}

struct Reading {
    let value: String
    let warning: Bool
    let received: Double

    func display(at now: Double) -> String {
        now-received > 5 ? "Stale" : value
    }
}

// Compile the bridge's ros2msg definition once per advertisement.
// CDR alignment starts immediately after the encapsulation header.
struct HealthLayout {
    let kind: Instrument
    private let offsets: [String:Int]
    private let length: Int

    init?(_ kind: Instrument, schema: String, definition: String) {
        let sizes = ["bool":1,"uint8":1,"int8":1,"uint16":2,"int16":2,
                     "uint32":4,"int32":4,"float32":4,"float64":8,"uint64":8,"int64":8]
        var required: [String:String]
        switch kind {
        case .battery: required = ["connected":"bool","remaining":"float32"]
        case .gps: required = ["fix_type":"uint8","satellites_used":"uint8"]
        case .alignment: required = ["cs_tilt_align":"bool","cs_yaw_align":"bool"]
        }
        var offset = 0
        var found = [String:Int]()
        var seekingReceiver = false
        var nested = false
        for line in definition.split(separator:"\n") {
            let code = line.prefix { $0 != "#" }
            let parts = code.split { $0.isWhitespace }
            guard !parts.isEmpty else { continue }
            if seekingReceiver {
                if parts.count == 2, parts[0] == "MSG:", parts[1].split(separator:"/").last == "SensorGnss" {
                    seekingReceiver = false
                    nested = true
                }
                continue
            }
            if parts[0] == "MSG:" { return nil }
            if code.contains("=") { continue }
            guard parts.count >= 2 else { return nil }
            let type = String(parts[0]), name = String(parts[1])
            if schema == "VehicleGnss", !nested, name == "receiver",
               type.split(separator:"/").last == "SensorGnss" {
                seekingReceiver = true
                continue
            }
            let spec = type.split(separator:"[")
            guard let primitive = spec.first, let size = sizes[String(primitive)] else { return nil }
            var count = 1
            if spec.count > 1 {
                guard spec.count == 2, spec[1].last == "]", let n = Int(spec[1].dropLast()),
                      (1...1024).contains(n) else { return nil }
                count = n
            }
            offset = (offset+size-1)/size*size
            if let expected = required[name] {
                guard type == expected, found[name] == nil else { return nil }
                found[name] = offset+17
            }
            offset += size*count
            if found.count == required.count { break }
        }
        guard found.count == required.count, schema != "VehicleGnss" || nested else { return nil }
        self.kind = kind
        offsets = found
        length = offset+17
    }

    func decode(_ b: [UInt8], at now: Double) -> Reading? {
        guard b.count >= length, b[0] == 1, b[13] == 0, b[14] == 1 else { return nil }
        func result(_ text: String, _ warn: Bool) -> Reading {
            Reading(value:text,warning:warn,received:now)
        }
        switch kind {
        case .battery:
            let connected = b[offsets["connected"]!]
            if connected == 0 { return result("Disconnected",true) }
            guard connected == 1 else { return nil }
            let i = offsets["remaining"]!
            var bits: UInt32 = 0
            for j in 0..<4 { bits |= UInt32(b[i+j]) << (8*j) }
            let fraction = Float(bitPattern:bits)
            guard fraction >= 0, fraction <= 1 else { return nil }
            return result("\(Int((fraction*100).rounded()))%",fraction <= 0.2)
        case .gps:
            let fix = Int(b[offsets["fix_type"]!])
            let sats = b[offsets["satellites_used"]!]
            let labels = ["No fix","No fix","2D","3D","DGPS","RTK float","RTK fixed","Unknown","Extrapolated"]
            guard fix < labels.count else { return nil }
            return result(labels[fix]+" · \(sats) sats",!(3...6).contains(fix))
        case .alignment:
            let tilt = b[offsets["cs_tilt_align"]!], yaw = b[offsets["cs_yaw_align"]!]
            guard tilt <= 1, yaw <= 1 else { return nil }
            let ready = tilt == 1 && yaw == 1
            return result(ready ? "Tilt + yaw" : "Incomplete",!ready)
        }
    }
}
