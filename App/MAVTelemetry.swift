import Foundation

// Receive-only MAVLink common dialect. A UDP datagram can contain multiple frames.
struct MAVTelemetry {
    struct Attitude {
        let roll, pitch, heading: Double
    }
    struct Position {
        let relativeAltitude, groundSpeed: Double
    }
    private(set) var log = SignalLog()
    var attitude: Attitude?
    var position: Position?
    private(set) var trail = Trail()
    var mode: String?
    var battery: Int?
    var gps: String?
    private(set) var version = 0
    private var arrival = [Int:Double]()
    var receiving: Bool { !arrival.isEmpty }

    mutating func expire(at now: Double) {
        log.now = now
        for (id,time) in arrival where now-time > (id == 30 || id == 33 ? 2 : 5) {
            arrival[id] = nil
            switch id {
            case 0: mode = nil
            case 1: battery = nil
            case 24: gps = nil
            case 30: attitude = nil
            case 33: position = nil; trail = Trail()
            default: break
            }
        }
    }

    // Common.xml CRC_EXTRA, MAVLink 1 payload length, maximum supported 2 length.
    private static let specs: [Int:(UInt8,Int,Int)] = [
        0:(50,9,9), 1:(124,31,43), 24:(24,30,52), 30:(39,28,28), 33:(104,28,28)
    ]

    private static func checksum(_ bytes: ArraySlice<UInt8>, extra: UInt8) -> UInt16 {
        var crc: UInt16 = 0xffff
        func accumulate(_ byte: UInt8) {
            var tmp = byte ^ UInt8(truncatingIfNeeded:crc)
            tmp ^= tmp << 4
            let v = UInt16(tmp)
            crc = (crc >> 8) ^ (v << 8) ^ (v << 3) ^ (v >> 4)
        }
        for byte in bytes { accumulate(byte) }
        accumulate(extra)
        return crc
    }

    mutating func receive(_ b: [UInt8], system: UInt8, at now: Double) {
        expire(at:now)
        var i = 0
        while i+8 <= b.count {
            let v2 = b[i] == 253
            guard v2 || b[i] == 254 else { i += 1; continue }
            let start = i + (v2 ? 10 : 6)
            let count = Int(b[i+1])
            let end = start+count
            let flags = v2 ? b[i+2] : 0
            let next = end+2+((flags & 1) == 1 ? 13 : 0)
            guard next <= b.count else { return }
            defer { i = next }
            // No signature verification or key storage. Drop all signed frames.
            guard flags == 0, b[i+(v2 ? 5 : 3)] == system,
                  b[i+(v2 ? 6 : 4)] == 1 else { continue }
            var id = Int(b[i+5])
            if v2 { id = Int(b[i+7]) | (Int(b[i+8]) << 8) | (Int(b[i+9]) << 16) }
            guard let (extra,minimum,maximum) = Self.specs[id],
                  v2 ? (1...maximum).contains(count) : count == minimum,
                  Self.checksum(b[(i+1)..<end],extra:extra) == UInt16(b[end]) | (UInt16(b[end+1]) << 8)
                  else { continue }
            // MAVLink 2 omits trailing zero bytes.
            var p = Array(b[start..<end])
            if count < minimum { p += [UInt8](repeating:0,count:minimum-count) }
            if update(id,p,now) {
                switch id {
                case 0:
                    log.record("HEARTBEAT.armed",p[6] & 128 == 0 ? 0 : 1,at:now)
                case 1:
                    if let battery { log.record("SYS_STATUS.battery %",Double(battery),at:now) }
                case 24:
                    log.record("GPS_RAW_INT.fix",Double(p[28]),at:now)
                    if p[29] < 255 { log.record("GPS_RAW_INT.satellites",Double(p[29]),at:now) }
                case 30:
                    if let a = attitude {
                        log.record("ATTITUDE.roll °",a.roll,at:now)
                        log.record("ATTITUDE.pitch °",a.pitch,at:now)
                        log.record("ATTITUDE.yaw °",a.heading,at:now)
                    }
                case 33:
                    if let a = attitude, let location = trail.points.last {
                        log.recordPose(.init(time:now,location:location,heading:a.heading,pitch:a.pitch,roll:a.roll))
                    }
                    if let p = position {
                        log.record("GLOBAL_POSITION_INT.alt m",p.relativeAltitude,at:now)
                        log.record("GLOBAL_POSITION_INT.speed m/s",p.groundSpeed,at:now)
                    }
                default: break
                }
                arrival[id] = now
                version = v2 ? 2 : 1
            }
        }
    }

    private mutating func update(_ id: Int, _ p: [UInt8], _ now: Double) -> Bool {
        func word(_ i: Int) -> UInt32 {
            var n: UInt32 = 0
            for j in 0..<4 { n |= UInt32(p[i+j]) << (8*j) }
            return n
        }
        func speed(_ i: Int) -> Double {
            Double(Int16(bitPattern:UInt16(p[i]) | (UInt16(p[i+1]) << 8)))/100
        }
        func degrees(_ i: Int) -> Double { Double(Float(bitPattern:word(i)))*180/Double.pi }
        switch id {
        case 0: // HEARTBEAT
            guard p[5] != 8, p[4] != 6 else { return false }
            let armed = p[6] & 128 != 0 ? "Armed" : "Disarmed"
            let px4 = [1:"Manual",2:"Altitude",3:"Position",4:"Auto",5:"Acro",6:"Offboard",7:"Stabilized",8:"Rattitude"]
            let custom = word(0)
            let label = p[5] == 12 ? px4[Int((custom >> 16) & 255)] : nil
            mode = armed + (p[6] & 1 == 1 ? " · " + (label ?? "Mode \(custom)") : "")
        case 1: // SYS_STATUS
            battery = p[30] <= 100 ? Int(p[30]) : nil
        case 24: // GPS_RAW_INT
            let labels = ["No GPS","No fix","2D","3D","DGPS","RTK float","RTK fixed","Static","PPP"]
            let fix = Int(p[28])
            gps = (fix < labels.count ? labels[fix] : "Unknown") + (p[29] == 255 ? "" : " · \(p[29]) sats")
        case 30: // ATTITUDE
            let r = degrees(4), pitch = degrees(8), yaw = degrees(12)
            guard abs(r) <= 180.01, abs(pitch) <= 90.01, abs(yaw) <= 180.01 else { return false }
            attitude = Attitude(roll:r,pitch:pitch,heading:yaw < 0 ? yaw+360 : yaw)
        case 33: // GLOBAL_POSITION_INT
            let lat = Double(Int32(bitPattern:word(4)))/1e7
            let lon = Double(Int32(bitPattern:word(8)))/1e7
            guard abs(lat) <= 90, abs(lon) <= 180 else { return false }
            trail.global(latitude:lat,longitude:lon,altitude:Double(Int32(bitPattern:word(16)))/1000,at:now)
            let x = speed(20), y = speed(22)
            position = Position(relativeAltitude:Double(Int32(bitPattern:word(16)))/1000,
                                groundSpeed:sqrt(x*x+y*y))
        default: return false
        }
        return true
    }
}
