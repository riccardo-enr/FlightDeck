import Foundation

struct Sample {
    let time, value: Double
}

struct SignalLog {
    private(set) var streams = [String:[Sample]]()
    struct Pose {
        let time: Double
        let location: Point3
        let heading, pitch, roll: Double
    }
    private var poses = [Pose]()
    var now = 0.0

    mutating func recordPose(_ pose: Pose) {
        if let prev = poses.last, pose.time-prev.time < 0.099 { return }
        now = max(now,pose.time)
        poses.append(pose)
        if poses.count > 320 { poses.removeFirst() }
    }

    func scene(at time: Double) -> FlightScene? {
        guard let pose = poses.last(where:{ $0.time <= time }), time-pose.time <= 2 else { return nil }
        var trail = Trail()
        var last: Double?
        for p in poses where p.time <= pose.time && pose.time-p.time <= 18 {
            if let last, p.time-last > 2 { trail = Trail() }
            trail.record(p.location,at:p.time)
            last = p.time
        }
        return FlightScene.measured(trail,heading:pose.heading,pitch:pose.pitch,roll:pose.roll)
    }

    mutating func retain(_ keys: [String]) { streams = streams.filter { keys.contains($0.key) } }

    mutating func record(_ key: String, _ value: Double, at time: Double) {
        guard value.isFinite, abs(value) < 1e15, time.isFinite else { return }
        now = max(now,time)
        if let last = streams[key]?.last, last.time > time { return }
        streams[key,default:[]].append(Sample(time:time,value:value))
        let count = streams[key]?.count ?? 0
        if count > 4096 { streams[key]?.removeFirst(512) }
        if let first = streams[key]?.first, time-first.time > 35 {
            streams[key] = streams[key]?.filter { time-$0.time <= 30 }
        }
    }

    func window(_ key: String, end: Double, seconds: Double) -> [Sample] {
        let points = streams[key] ?? []
        return points.filter { $0.time >= end-seconds && $0.time <= end }
    }

    func frequency(_ key: String) -> Double? {
        guard let points = streams[key], let end = points.last?.time, now-end <= 2 else { return nil }
        let recent = points.suffix(100)
        guard let start = recent.first?.time, end > start else { return nil }
        return Double(recent.count-1)/(end-start)
    }
}

// Fixed-layout ROS 2 .msg prefix. Stop at variable-size or compound members.
struct NumericField {
    let name, type: String
    let offset, size: Int

    static func parse(_ definition: String) -> [NumericField] {
        let widths = ["bool":1,"byte":1,"char":1,"int8":1,"uint8":1,
                      "int16":2,"uint16":2,"int32":4,"uint32":4,"float32":4,
                      "int64":8,"uint64":8,"float64":8]
        var fields = [NumericField]()
        var offset = 0
        for line in definition.split(separator:"\n") {
            let code = line.prefix { $0 != "#" }
            let parts = code.split { $0.isWhitespace }
            if parts.isEmpty { continue }
            if parts[0] == "MSG:" || parts[0].hasPrefix("===") { break }
            if parts[0].contains("=") { break }
            if code.contains("=") { continue }
            guard parts.count >= 2 else { break }
            let spec = parts[0].split(separator:"[")
            guard let base = spec.first, let size = widths[String(base)] else { break }
            var count = 1
            if spec.count > 1 {
                guard spec.count == 2, spec[1].last == "]",
                      let n = Int(spec[1].dropLast()), (1...256).contains(n) else { break }
                count = n
            }
            offset = (offset+size-1)/size*size
            for index in 0..<count {
                let name = String(parts[1]) + (spec.count == 1 ? "" : "[\(index)]")
                fields.append(NumericField(name:name,type:String(base),offset:offset+17,size:size))
                offset += size
                if fields.count >= 256 { return fields }
            }
        }
        return fields
    }

    func decode(_ bytes: [UInt8]) -> Double? {
        guard bytes.count >= offset+size, bytes[0] == 1, bytes[13] == 0, bytes[14] == 1 else { return nil }
        var bits: UInt64 = 0
        for i in 0..<size { bits |= UInt64(bytes[offset+i]) << (8*i) }
        let value: Double
        switch type {
        case "float32": value = Double(Float(bitPattern:UInt32(truncatingIfNeeded:bits)))
        case "float64": value = Double(bitPattern:bits)
        case "int8","int16","int32","int64":
            let shift = 64-8*size
            value = Double(Int64(bitPattern:bits << shift) >> shift)
        default: value = Double(bits)
        }
        return value.isFinite ? value : nil
    }
}

struct WorkspaceSelection {
    var names: [String]
    var seconds = 10
    var units = [String:String]()

    mutating func toggle(_ key: String) {
        if let i = names.firstIndex(of:key) { names.remove(at:i) }
        else if names.count < 4 { names.append(key) }
    }
}

enum DemoSignals {
    static let names = ["Tracking error","HOSM X","Thrust","Roll rate","Pitch rate","Yaw rate","Solver time","Frequency","HOSM Y","HOSM Z","NMPC cost","MPPI cost","Effective samples","Jitter","Missed deadline","Converged","East","East ref","North","North ref","Up","Up ref"]
    static let units = ["cm","N","N","°/s","°/s","°/s","ms","Hz","N","N","","","","ms","","","m","m","m","m","m","m"]
    static let groups = ["Flight","NMPC","MPPI","HOSM"]
    static let presets = [[16,17],[0,6,10],[11,12],[1,8,9]]
    static func value(_ i: Int,_ x: Double) -> Double {
        switch i {
        case 0: return errorCM(x)
        case 1: return 1.3*sin(x)+0.4*cos(4*x)
        case 2: return 16+cos(x*2)
        case 3: return 2.94*cos(x*0.42)
        case 4: return 1.95*cos(x*0.65)
        case 5: return 3.4*cos(x*0.2)
        case 6: return 6+0.9*sin(6*x)+5*pow(max(0,sin(x)),16)
        case 7: return 100+0.7*cos(4*x)
        case 8: return 0.8*sin(1.7*x)
        case 9: return 0.6*cos(2.4*x)
        case 10: return 3+errorCM(x)*0.4+sin(x)
        case 11: return 15+4*sin(2*x)+cos(5*x)
        case 12: return 82+19*cos(2*x)+3*sin(7*x)
        case 13: return 1000/value(7,x)-10
        case 14: return value(6,x) > 1000/value(7,x) ? 1:0
        case 15: return value(6,x) < 11.5 ? 1:0
        default:
            let p = FlightScene.simulatedPoint(x,actual:i%2 == 0)
            return i < 18 ? p.x : (i < 20 ? -p.z : p.y)
        }
    }
}
