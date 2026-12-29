import Foundation

struct Odometry {
    let roll, pitch, heading, altitude: Double
    let speed: Double?
    let location: Point3?

    // Foxglove v1 MessageData header followed by ROS 2 CDR_LE.
    // Offsets below are relative to the first field after encapsulation.
    init?(_ bytes: [UInt8], subscription: UInt32) {
        let base = 17
        guard bytes.count >= base + 114, bytes[0] == 1,
              bytes[13] == 0, bytes[14] == 1 else { return nil }
        func word(_ i: Int) -> UInt32 {
            var result: UInt32 = 0
            for j in 0..<4 {
                result |= UInt32(bytes[i+j]) << (8*j)
            }
            return result
        }
        guard word(1) == subscription, bytes[base+16] == 1 else { return nil } // NED
        func scalar(_ offset: Int) -> Double {
            Double(Float(bitPattern: word(base+offset)))
        }
        let zDown = scalar(28)
        let q = [scalar(32), scalar(36), scalar(40), scalar(44)]
        let norm = sqrt(q.reduce(0.0) { $0 + $1*$1 })
        guard norm > 0.95, norm < 1.05, zDown.isFinite, abs(zDown) < 1e7 else { return nil }
        let w = q[0]/norm, x = q[1]/norm, y = q[2]/norm, z = q[3]/norm
        let deg = 180.0 / Double.pi
        roll = atan2(2*(w*x+y*z), 1-2*(x*x+y*y))*deg
        pitch = asin(max(-1.0, min(1.0, 2*(w*y-z*x))))*deg
        let yaw = atan2(2*(w*z+x*y), 1-2*(y*y+z*z))*deg
        heading = yaw < 0 ? yaw+360 : yaw
        altitude = -zDown
        let north = scalar(20), east = scalar(24)
        location = abs(north) < 1e7 && abs(east) < 1e7 ? Point3(east,-zDown,-north) : nil
        let v = [scalar(52), scalar(56), scalar(60)]
        let magnitude = sqrt(v.reduce(0.0) { $0 + $1*$1 })
        speed = (1...3).contains(bytes[base+48]) && magnitude < 1e6 ? magnitude : nil
    }
}
