import SwiftUI
import Foundation

struct BridgeView: View {
    @State private var tab = 0
    @Environment(\.dismiss) private var dismiss
    #if os(iOS)
    @StateObject private var link = BridgeLink()
    @AppStorage("bridgeURL") private var address = "ws://jetson.local:8765"
    @AppStorage("odometryTopic") private var topic = "/fmu/out/vehicle_odometry"
    #endif

    var body: some View {
        ZStack {
            panel.ignoresSafeArea()
            ScrollView {
                VStack(spacing:18) {
                    HStack {
                        Text("Telemetry").font(.title.bold())
                        Spacer()
                        Button("Back to SIM") { dismiss() }.foregroundStyle(ice)
                    }
                    HStack(spacing:4) {
                        source("ROS 2",0)
                        source("MAVLink",1)
                        #if os(iOS)
                        source("Logs",2)
                        #endif
                    }.padding(4).background(Color.black.opacity(0.35)).clipShape(RoundedRectangle(cornerRadius:14))
                    if tab == 0 { foxglove }
                    else if tab == 1 { MAVPanel() }
                    #if os(iOS)
                    if tab == 2 { LogsPanel() }
                    #endif
                }.padding(20)
            }
        }.foregroundStyle(.white).preferredColorScheme(.dark)
        #if os(iOS)
        .onDisappear { link.stop() }
        #endif
    }

    private func source(_ label: String, _ index: Int) -> some View {
        Button {
            #if os(iOS)
            if index != 0 { link.stop() }
            #endif
            tab = index
        } label: {
            Text(label).font(.headline).frame(maxWidth:.infinity).frame(height:42)
                .foregroundStyle(tab == index ? Color.black : dim)
                .background(tab == index ? ice : Color.clear)
                .clipShape(RoundedRectangle(cornerRadius:10))
        }.buttonStyle(.plain)
    }

    @ViewBuilder private var foxglove: some View {
        mono("FOXGLOVE BRIDGE  /  READ ONLY",13,ice)
        #if os(iOS)
        if let sample = link.sample {
            mono("● LIVE",14,mint)
            Horizon(roll:sample.roll,pitch:sample.pitch)
            mono("Roll "+num(sample.roll)+"°    Pitch "+num(sample.pitch)+"°",15)
            mono("Heading "+num(sample.heading)+"°",15)
            mono("Local altitude "+num(sample.altitude)+" m",15)
            mono("Speed "+(sample.speed.map(num) ?? "—")+" m/s",15)
            if !link.trail.points.isEmpty {
                FlightViewer(scene:.measured(link.trail,heading:sample.heading,pitch:sample.pitch,roll:sample.roll),live:true)
            }
            Text(topic).font(.caption).foregroundStyle(dim)
        } else {
            Text(link.status).foregroundStyle(amber)
        }
        if link.active {
            VStack(spacing:14) {
                ForEach(Instrument.allCases,id: \.rawValue) { kind in
                    let reading = link.readings[kind]
                    let stale = link.stale.contains(kind)
                    HStack {
                        Text(kind.title)
                        Spacer()
                        mono(stale ? "Stale" : (reading?.value ?? "—"),14,
                             stale || reading?.warning == true ? amber : ice)
                    }
                }
                HStack {
                    Text("Bridge RTT")
                    Spacer()
                    mono(link.roundTripMS.map { "\($0) ms" } ?? "—",14,ice)
                }
            }.padding().background(Color.black.opacity(0.25)).clipShape(RoundedRectangle(cornerRadius:16))
            Button("Disconnect") { link.stop() }.buttonStyle(.bordered)
            LiveStudio(source:"ROS 2",log:link.log,keys:link.fieldNames) { link.select($0) }
        } else {
            VStack(alignment:.leading,spacing:10) {
                Text("Bridge URL")
                TextField("ws://jetson.local:8765",text:$address).keyboardType(.URL)
                Text("PX4 odometry topic")
                TextField("/fmu/out/vehicle_odometry",text:$topic)
            }.textInputAutocapitalization(.never).autocorrectionDisabled().textFieldStyle(.roundedBorder)
            Button("Connect") { link.start(address,topic) }.buttonStyle(.borderedProminent)
            Text("Use ws:// only on trusted Wi-Fi. Use wss:// for encrypted telemetry.").foregroundStyle(dim)
        }
        #else
        Text("Open FlightDeck in the native iPhone app to connect to your Jetson over Wi-Fi. This preview runs the simulator only.")
        mono("/fmu/out/vehicle_odometry",13,dim)
        #endif
    }
}
