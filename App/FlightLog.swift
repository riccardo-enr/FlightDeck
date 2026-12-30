#if !arch(wasm32) // The browser preview has no C++ core.
import Foundation
import FlightDeckCore

// A recorded flight, read and measured by the core that the Linux app uses.
// Safe to load on one thread and use on another, but not on both at once.
final class FlightLog: @unchecked Sendable {
    struct Problem: LocalizedError {
        let errorDescription: String?
        init(_ text: String) { errorDescription = text }
    }
    struct Moment {
        let time: Double
        let label: String
        let kind: Int // FD_ERROR_PEAK and so on
    }
    struct Match {
        let offset, residual: Double
        let a, b: fd_stats
    }
    static let signals = (0..<fd_signals()).map {
        (name:String(cString:fd_signal_name($0)),unit:String(cString:fd_signal_unit($0)))
    }

    let name: String
    let vehicles: [String]
    private(set) var vehicle = 0
    private let run: OpaquePointer

    init(path: String) throws {
        let file = URL(fileURLWithPath:path).lastPathComponent
        var reason = [CChar](repeating:0,count:1024)
        guard let opened = fd_run_open(path,&reason,reason.count) else {
            throw Problem(String(cString:reason).replacingOccurrences(of:path,with:file))
        }
        run = opened
        name = file
        vehicles = (0..<fd_run_vehicles(opened)).map { String(cString:fd_run_vehicle(opened,$0)) }
    }
    deinit { fd_run_free(run) }

    func select(_ index: Int) {
        fd_run_select(run,Int32(index))
        vehicle = index
    }

    var start: Double { fd_run_start(run) }
    var end: Double { fd_run_end(run) }
    var available: [Int] { Self.signals.indices.filter { fd_run_has(run,Int32($0)) } }
    var hasReference: Bool { fd_run_has(run,0) }
    var moments: [Moment] {
        (0..<fd_run_events(run)).map { i in
            var time = 0.0
            var kind: Int32 = 0
            let label = String(cString:fd_run_event(run,i,&time,&kind))
            return Moment(time:time,label:label,kind:Int(kind))
        }
    }

    func stats(from: Double, to: Double) -> fd_stats { fd_run_stats(run,from,to) }

    func curve(_ signal: Int, from: Double, to: Double, limit: Int = 300) -> [Sample] {
        var times = [Double](repeating:0,count:limit)
        var values = times
        let n = fd_run_curve(run,Int32(signal),from,to,&times,&values,limit)
        return (0..<n).map { Sample(time:times[$0],value:values[$0]) }
    }

    private func path(reference: Bool, from: Double, to: Double) -> [Point3] {
        let limit = 180
        var ned = [Float](repeating:0,count:3*limit)
        let n = fd_run_path(run,reference,from,to,&ned,limit)
        return (0..<n).map { Point3(north:Double(ned[3*$0]),east:Double(ned[3*$0+1]),down:Double(ned[3*$0+2])) }
    }

    // The vehicle at a time, with the path that led there.
    func readout(at time: Double, seconds: Double = 20) -> Readout {
        var s = fd_state()
        let known = Int(fd_run_state(run,time,&s))
        var r = Readout()
        if known & FD_STATUS != 0 {
            r.status.append(.init(name:"Mode",value:String(cString:s.mode).capitalized+(s.armed ? "" : ", disarmed"),warn:!s.armed))
        }
        if known & FD_BATTERY != 0 {
            r.status.append(.init(name:"Battery",value:"\(Int(s.battery.rounded()))%",warn:s.battery < 25))
        }
        if known & FD_GPS != 0 {
            r.status.append(.init(name:"GPS",value:MAVTelemetry.gpsLabel(fix:Int(s.fix),satellites:Int(s.satellites)),warn:s.fix < 3))
        }
        if known & FD_ATTITUDE != 0 {
            r.roll = s.roll
            r.pitch = s.pitch
            r.heading = s.yaw < 0 ? s.yaw+360 : s.yaw
        }
        if known & FD_POSITION != 0 {
            r.altitude = -s.down
            r.speed = sqrt(s.velNorth*s.velNorth+s.velEast*s.velEast+s.velDown*s.velDown)
        }
        if known & FD_ATTITUDE != 0, known & FD_POSITION != 0 {
            r.scene = FlightScene.measured(path(reference:false,from:time-seconds,to:time),
                                           reference:path(reference:true,from:time-seconds,to:time),
                                           heading:s.yaw,pitch:s.pitch,roll:s.roll)
        }
        return r
    }

    // The whole flight at a glance: tracking error, or altitude when there is no reference.
    func overview() -> [Sample] {
        if hasReference { return curve(0,from:start,to:end) }
        let first = start, length = end-first
        return (0...200).compactMap { i in
            var s = fd_state()
            let time = first+length*Double(i)/200
            guard Int(fd_run_state(run,time,&s)) & FD_POSITION != 0 else { return nil }
            return Sample(time:time,value:-s.down)
        }
    }

    // PX4 does not log the reference that uavlib-ros2's figure-eight follows.
    func rebuildReference() -> Bool { fd_run_rebuild_reference(run) }

    func match(from: Double, to: Double, with other: FlightLog) throws -> Match {
        var offset = 0.0, residual = 0.0
        if let reason = fd_run_match(run,from,to,other.run,&offset,&residual) {
            throw Problem(String(cString:reason))
        }
        return Match(offset:offset,residual:residual,a:stats(from:from,to:to),
                     b:other.stats(from:from+offset,to:to+offset))
    }
}
#endif
