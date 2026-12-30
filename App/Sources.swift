#if os(iOS)
import SwiftUI

enum Source { case simulation, ros, mavlink, log }

extension BridgeLink {
    var readout: Readout {
        var r = Readout()
        for kind in Instrument.allCases {
            guard let reading = readings[kind] else { continue }
            let old = stale.contains(kind)
            r.status.append(.init(name:kind.title,value:old ? "Stale":reading.value,warn:old || reading.warning))
        }
        if let roundTripMS { r.status.append(.init(name:"Bridge",value:"\(roundTripMS) ms round trip")) }
        guard let sample else { return r }
        r.roll = sample.roll
        r.pitch = sample.pitch
        r.heading = sample.heading
        r.altitude = sample.altitude
        r.speed = sample.speed
        if !trail.points.isEmpty {
            r.scene = .measured(trail,heading:sample.heading,pitch:sample.pitch,roll:sample.roll)
        }
        return r
    }
}

struct SourcesView: View {
    @Binding var source: Source
    @ObservedObject var link: BridgeLink
    @ObservedObject var listener: MAVListener
    @ObservedObject var book: LogBook
    @Environment(\.dismiss) private var dismiss
    @AppStorage("bridgeURL") private var address = "ws://jetson.local:8765"
    @AppStorage("odometryTopic") private var topic = "/fmu/out/vehicle_odometry"
    @AppStorage("mavPort") private var port = "14550"
    @AppStorage("mavSystem") private var system = "1"
    @State private var editing: Source?
    @State private var picking = false

    var body: some View {
        NavigationStack {
            List {
                Section("Live") {
                    ros
                    mavlink
                }.listRowBackground(raised)
                recordings.listRowBackground(raised)
                Section {
                    entry("Simulation","A made-up flight, to try the app",violet,source == .simulation) { choose(.simulation) }
                }.listRowBackground(raised)
            }
            .scrollContentBackground(.hidden).background(back)
            .navigationTitle("Sources").navigationBarTitleDisplayMode(.inline)
            .toolbar { ToolbarItem(placement:.confirmationAction) { Button("Done") { dismiss() } } }
        }
        .tint(ice).preferredColorScheme(.dark)
        .fileImporter(isPresented:$picking,allowedContentTypes:[.data],allowsMultipleSelection:true) { result in
            switch result {
            case .success(let urls):
                Task {
                    let before = book.replays.count
                    await book.open(urls)
                    if book.replays.count > before && book.message.isEmpty { choose(.log) }
                }
            case .failure(let error): book.message = error.localizedDescription
            }
        }
    }

    private func choose(_ next: Source) {
        source = next
        dismiss()
    }

    private func entry(_ title: String,_ detail: String,_ color: Color,_ selected: Bool,_ action: @escaping () -> Void) -> some View {
        Button(action:action) {
            HStack(spacing:12) {
                Circle().fill(color).frame(width:8,height:8)
                VStack(alignment:.leading,spacing:2) {
                    Text(title).foregroundStyle(.white).lineLimit(1).truncationMode(.middle)
                    Text(detail).font(.caption).foregroundStyle(dim)
                }
                Spacer()
                if selected { Image(systemName:"checkmark").foregroundStyle(ice) }
            }.contentShape(Rectangle())
        }.accessibilityAddTraits(selected ? .isSelected:[])
    }

    private func field(_ title: String,_ hint: String,_ text: Binding<String>,_ keyboard: UIKeyboardType) -> some View {
        LabeledContent(title) {
            TextField(hint,text:text).multilineTextAlignment(.trailing).keyboardType(keyboard)
                .textInputAutocapitalization(.never).autocorrectionDisabled()
        }.foregroundStyle(.white)
    }

    @ViewBuilder private var ros: some View {
        entry("ROS 2",link.active ? link.status:"Through Foxglove Bridge",link.sample == nil ? (link.active ? amber:line):mint,source == .ros) {
            if link.active { choose(.ros) } else { editing = editing == .ros ? nil:.ros }
        }
        if link.active {
            Button("Disconnect",role:.destructive) { link.stop() }
        } else if editing == .ros {
            field("Bridge","ws://jetson.local:8765",$address,.URL)
            field("Odometry","/fmu/out/vehicle_odometry",$topic,.URL)
            Button("Connect") {
                listener.stop()
                link.start(address,topic)
                choose(.ros)
            }
            Text("Use ws:// only on trusted Wi-Fi. Use wss:// for encrypted telemetry.").font(.caption).foregroundStyle(dim)
        }
    }

    @ViewBuilder private var mavlink: some View {
        entry("MAVLink",listener.active ? listener.status:"UDP port "+port,listener.telemetry.receiving ? mint:(listener.active ? amber:line),source == .mavlink) {
            if listener.active { choose(.mavlink) } else { editing = editing == .mavlink ? nil:.mavlink }
        }
        if listener.active {
            Button("Stop listening",role:.destructive) { listener.stop() }
        } else if editing == .mavlink {
            field("UDP port","14550",$port,.numberPad)
            field("Vehicle system ID","1",$system,.numberPad)
            Button("Start listening") {
                link.stop()
                listener.start(port:port,systemID:system)
                choose(.mavlink)
            }
            Text("Send unsigned MAVLink to this iPhone’s IP address on trusted Wi-Fi. FlightDeck never sends anything back.").font(.caption).foregroundStyle(dim)
        }
    }

    private var recordings: some View {
        Section("Flight logs") {
            ForEach(book.replays) { replay in
                entry(replay.run.name,clock(replay.run.end-replay.run.start)+" long",ice,source == .log && book.current == replay.id) {
                    book.current = replay.id
                    choose(.log)
                }
                .swipeActions { Button("Close",role:.destructive) { book.close(replay.id) } }
            }
            Button(book.opening ? "Opening…":"Open .ulg or .tlog files") { picking = true }.disabled(book.opening)
            if !book.message.isEmpty { Text(book.message).font(.callout).foregroundStyle(amber) }
        }
    }
}
#endif
