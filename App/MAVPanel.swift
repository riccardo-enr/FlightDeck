import SwiftUI

struct MAVPanel: View {
    #if os(iOS)
    @StateObject private var listener = MAVListener()
    @AppStorage("mavPort") private var port = "14550"
    @AppStorage("mavSystem") private var system = "1"
    #else
    private var example: MAVTelemetry {
        var state = MAVTelemetry()
        state.receive(mavFixture2,system:1,at:0)
        return state
    }
    #endif

    var body: some View {
        VStack(spacing:16) {
            mono("MAVLINK  /  UDP  /  READ ONLY",13,ice)
            #if os(iOS)
            Text(listener.status).foregroundStyle(dim)
            if listener.active {
                if listener.telemetry.receiving {
                    mono("● LIVE  ·  MAVLink \(listener.telemetry.version)",13,mint)
                    MAVInstruments(state:listener.telemetry)
                    if let a = listener.telemetry.attitude, !listener.telemetry.trail.points.isEmpty {
                        FlightViewer(scene:.measured(listener.telemetry.trail,heading:a.heading,pitch:a.pitch,roll:a.roll),live:true)
                    }
                } else {
                    Text("Waiting for telemetry from system \(system), component 1.").foregroundStyle(amber)
                }
                Button("Stop listening") { listener.stop() }.buttonStyle(.bordered)
                LiveStudio(source:"MAVLink",log:listener.telemetry.log,keys:listener.telemetry.log.streams.keys.sorted())
            } else {
                VStack(alignment:.leading,spacing:10) {
                    Text("Local UDP port")
                    TextField("14550",text:$port)
                    Text("Vehicle system ID")
                    TextField("1",text:$system)
                }.keyboardType(.numberPad).textFieldStyle(.roundedBorder)
                Button("Start listening") { listener.start(port:port,systemID:system) }
                    .buttonStyle(.borderedProminent)
                Text("On trusted Wi-Fi, stream unsigned MAVLink 1 or 2 to this iPhone’s IP address and UDP port. FlightDeck sends no heartbeat or commands.")
                    .foregroundStyle(dim)
            }
            #else
            mono("OFFLINE SAMPLE  ·  SYS 1",13,amber)
            MAVInstruments(state:example)
            Text("Live UDP requires the iPhone app. Default port 14550.").foregroundStyle(dim)
            #endif
        }
        #if os(iOS)
        .onDisappear { listener.stop() }
        #endif
    }
}

struct MAVInstruments: View {
    let state: MAVTelemetry

    var body: some View {
        VStack(spacing:12) {
            if let a = state.attitude {
                Horizon(roll:a.roll,pitch:a.pitch)
                mono("Roll "+num(a.roll)+"°    Pitch "+num(a.pitch)+"°",15)
            } else {
                Text("Attitude unavailable").foregroundStyle(amber)
            }
            VStack(spacing:14) {
                row("Flight mode",state.mode)
                row("Heading",state.attitude.map { num($0.heading)+"°" })
                row("Relative altitude",state.position.map { num($0.relativeAltitude)+" m" })
                row("Ground speed",state.position.map { num($0.groundSpeed)+" m/s" })
                row("Battery",state.battery.map { "\($0)%" },(state.battery ?? 100) <= 20)
                row("GPS",state.gps)
            }.padding().background(Color.black.opacity(0.25)).clipShape(RoundedRectangle(cornerRadius:16))
        }
    }

    private func row(_ title: String, _ value: String?, _ warn: Bool = false) -> some View {
        HStack {
            Text(title).font(.system(size:15))
            Spacer()
            mono(value ?? "—",14,warn ? amber:ice)
        }
    }
}
