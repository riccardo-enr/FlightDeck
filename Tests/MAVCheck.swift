let mavFixture1: [UInt8] = [254, 9, 0, 1, 1, 0, 0, 0, 6, 0, 2, 12, 129, 4, 3, 72, 82, 254, 31, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 40, 60, 200, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 76, 116, 106, 254, 30, 2, 1, 1, 24, 100, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 3, 17, 240, 63, 254, 28, 3, 1, 1, 30, 100, 0, 0, 0, 174, 71, 97, 62, 41, 92, 143, 61, 195, 245, 200, 191, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 175, 6, 254, 28, 4, 1, 1, 33, 100, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 8, 82, 0, 0, 68, 72, 0, 0, 212, 254, 144, 1, 0, 0, 0, 0, 92, 10]

func checkMAV() -> String {
    for version in [1,2] {
        let packet = version == 1 ? mavFixture1 : mavFixture2
        var state = MAVTelemetry()
        state.receive(packet,system:2,at:0)
        guard !state.receiving else { return "Wrong vehicle" }
        for i in 0..<packet.count {
            var partial = MAVTelemetry()
            partial.receive(Array(packet.prefix(i)),system:1,at:0)
            guard partial.position == nil else { return "Truncated frame" }
        }
        var damaged = packet
        damaged[damaged.count-1] ^= 1
        state.receive(damaged,system:1,at:0)
        guard state.position == nil else { return "CRC" }
        state.receive(packet,system:1,at:1)
        guard state.version == version, state.battery == 76, state.mode == "Armed · Offboard",
              state.gps == "3D · 17 sats", state.position?.groundSpeed == 5,
              state.position?.relativeAltitude == 18.5, let a = state.attitude,
              abs(a.roll-12.605) < 0.01, abs(a.pitch-4.01) < 0.01,
              abs(a.heading-270.05) < 0.01 else { return "MAVLink v\(version)" }
        state.expire(at:4)
        guard state.attitude == nil, state.position == nil, state.battery == 76 else { return "Expiry" }
        state.expire(at:7)
        guard !state.receiving, state.battery == nil else { return "Stale" }
    }
    return "PASS"
}
