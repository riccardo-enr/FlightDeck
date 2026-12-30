import Foundation
#if !arch(wasm32) // The browser preview has no C++ core.
import FlightDeckCore

private final class LiveCore {
    let handle: OpaquePointer = fd_live_new()
    deinit { fd_live_free(handle) }
}
#endif

// Receive-only MAVLink. The shared core decodes it, and this keeps what the panel shows.
struct MAVTelemetry {
    struct Attitude {
        let roll, pitch, heading: Double
    }
    struct Position {
        let altitude, groundSpeed: Double
    }
    private(set) var log = SignalLog()
    var attitude: Attitude?
    var position: Position?
    private(set) var trail = Trail()
    var mode: String?
    var battery: Int?
    var gps: String?
    private(set) var version = 0
    private enum Part { case status, battery, gps, attitude, position }
    private var arrival = [Part:Double]()
    private var local = false
    var receiving: Bool { !arrival.isEmpty }

    var readout: Readout {
        var r = Readout()
        if let mode { r.status.append(.init(name:"Mode",value:mode,warn:mode.hasPrefix("Disarmed"))) }
        if let battery { r.status.append(.init(name:"Battery",value:"\(battery)%",warn:battery < 25)) }
        if let gps { r.status.append(.init(name:"GPS",value:gps)) }
        r.roll = attitude?.roll
        r.pitch = attitude?.pitch
        r.heading = attitude?.heading
        r.altitude = position?.altitude
        r.speed = position?.groundSpeed
        if let a = attitude, !trail.points.isEmpty {
            r.scene = .measured(trail,heading:a.heading,pitch:a.pitch,roll:a.roll)
        }
        return r
    }

    static func gpsLabel(fix: Int, satellites: Int) -> String {
        let labels = ["No GPS","No fix","2D","3D","DGPS","RTK float","RTK fixed","Static","PPP"]
        return (labels.indices.contains(fix) ? labels[fix] : "Unknown") + (satellites < 0 ? "" : " · \(satellites) sats")
    }

    mutating func expire(at now: Double) {
        log.now = now
        for (part,time) in arrival where now-time > (part == .attitude || part == .position ? 2 : 5) {
            arrival[part] = nil
            switch part {
            case .status: mode = nil
            case .battery: battery = nil
            case .gps: gps = nil
            case .attitude: attitude = nil
            case .position: position = nil; trail = Trail()
            }
        }
    }

    #if !arch(wasm32)
    private let core = LiveCore()

    mutating func receive(_ bytes: [UInt8], system: UInt8, at now: Double) {
        expire(at:now)
        fd_live_feed(core.handle,bytes,bytes.count,Int32(system),now)
        var s = fd_state()
        while true {
            let changed = Int(fd_live_next(core.handle,&s))
            if changed == 0 { break }
            version = Int(s.mavlink)
            if changed & FD_STATUS != 0 {
                arrival[.status] = now
                mode = (s.armed ? "Armed" : "Disarmed") + " · " + String(cString:s.mode).capitalized
                log.record("HEARTBEAT.armed",s.armed ? 1 : 0,at:now)
            }
            if changed & FD_BATTERY != 0 {
                arrival[.battery] = now
                battery = Int(s.battery.rounded())
                log.record("SYS_STATUS.battery %",s.battery.rounded(),at:now)
            }
            if changed & FD_GPS != 0 {
                arrival[.gps] = now
                gps = Self.gpsLabel(fix:Int(s.fix),satellites:Int(s.satellites))
                log.record("GPS_RAW_INT.fix",Double(s.fix),at:now)
                if s.satellites >= 0 { log.record("GPS_RAW_INT.satellites",Double(s.satellites),at:now) }
            }
            if changed & FD_ATTITUDE != 0 {
                arrival[.attitude] = now
                let heading = s.yaw < 0 ? s.yaw+360 : s.yaw
                attitude = Attitude(roll:s.roll,pitch:s.pitch,heading:heading)
                log.record("ATTITUDE.roll °",s.roll,at:now)
                log.record("ATTITUDE.pitch °",s.pitch,at:now)
                log.record("ATTITUDE.yaw °",heading,at:now)
            }
            if changed & FD_POSITION != 0 {
                arrival[.position] = now
                // The two position sources have different origins.
                if s.localPosition != local { trail = Trail(); local = s.localPosition }
                trail.record(Point3(north:s.north,east:s.east,down:s.down),at:now)
                let speed = sqrt(s.velNorth*s.velNorth+s.velEast*s.velEast)
                position = Position(altitude:-s.down,groundSpeed:speed)
                if let a = attitude, let location = trail.points.last {
                    log.recordPose(.init(time:now,location:location,heading:a.heading,pitch:a.pitch,roll:a.roll))
                }
                log.record("POSITION.altitude m",-s.down,at:now)
                log.record("POSITION.speed m/s",speed,at:now)
            }
        }
    }
    #endif
}
