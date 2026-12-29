import Foundation

func checkOdometry() -> String {
    // Independent wire fixture: subscription 1, NED, 12 m up, yaw +90°, 3-4-5 m/s.
    var frame = [UInt8](repeating:0,count:131)
    frame[0] = 1
    frame[1] = 1
    frame[14] = 1
    frame[33] = 1
    frame[65] = 1
    func put(_ at: Int, _ value: Float) {
        for j in 0..<4 {
            frame[at+j] = UInt8(truncatingIfNeeded:value.bitPattern >> (8*j))
        }
    }
    put(45,-12)
    put(49,0.70710677)
    put(61,0.70710677)
    put(69,3)
    put(73,4)
    func read() -> Odometry? { Odometry(frame,subscription:1) }
    guard let s = read(), abs(s.heading-90) < 0.001, s.altitude == 12,
          s.speed == 5, s.roll == 0, s.pitch == 0 else { return "Bad pose" }
    for i in 0..<frame.count {
        if Odometry(Array(frame.prefix(i)),subscription:1) != nil { return "Accepted truncated data" }
    }
    for i in [0,1,14,33] {
        frame[i] = 0
        if read() != nil { return "Accepted invalid header or frame" }
        frame[i] = 1
    }
    put(69,.nan)
    guard let partial = read(), partial.speed == nil else { return "Invalid speed" }
    put(49,.nan)
    guard read() == nil else { return "Invalid quaternion" }
    return "PASS"
}
