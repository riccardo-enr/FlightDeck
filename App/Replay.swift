#if os(iOS)
import SwiftUI
import FlightDeckCore

// One opened log and where its viewer is.
@MainActor final class Replay: ObservableObject, Identifiable {
    let run: FlightLog
    @Published private(set) var cursor: Double
    @Published private(set) var end: Double // of the part shown in the plots
    @Published var seconds = 10 { didSet { seek(cursor) } }
    @Published var signals: [Int]
    @Published var speed = 1.0
    @Published private(set) var playing = false
    @Published private(set) var stats: fd_stats
    @Published private(set) var moments: [FlightLog.Moment]
    @Published private(set) var overview: [Sample]
    private var ticking: Task<Void,Never>?

    init(_ run: FlightLog) {
        self.run = run
        cursor = run.start
        end = min(run.end,run.start+10)
        signals = Array(run.available.prefix(3))
        stats = run.stats(from:run.start,to:run.end)
        moments = run.moments
        overview = run.overview()
    }

    var from: Double { end-Double(seconds) }
    var lag: Binding<Double> {
        Binding(get:{ self.end-self.cursor },set:{ self.cursor = max(self.run.start,self.end-$0) })
    }

    // Moves the plotted part only when the cursor would leave it.
    func seek(_ time: Double) {
        cursor = min(run.end,max(run.start,time))
        let length = Double(seconds)
        if cursor > end { end = cursor }
        if cursor < end-length { end = cursor+length/2 }
        end = min(max(end,run.start+length),max(run.end,run.start+length))
    }

    func toggle() {
        playing.toggle()
        ticking?.cancel()
        guard playing else { return }
        if cursor >= run.end { seek(run.start) }
        ticking = Task { [weak self] in
            while !Task.isCancelled {
                try? await Task.sleep(for:.milliseconds(50))
                guard let self, !Task.isCancelled else { return }
                self.seek(self.cursor+0.05*self.speed)
                if self.cursor >= self.run.end { self.playing = false; return }
            }
        }
    }

    func pause() { if playing { toggle() } }

    func select(_ vehicle: Int) {
        run.select(vehicle)
        refresh()
        seek(run.start)
    }

    func rebuildReference() -> Bool {
        guard run.rebuildReference() else { return false }
        refresh()
        return true
    }

    private func refresh() {
        signals = Array(run.available.prefix(3))
        stats = run.stats(from:run.start,to:run.end)
        moments = run.moments
        overview = run.overview()
    }
}

@MainActor final class LogBook: ObservableObject {
    @Published private(set) var replays = [Replay]()
    @Published private(set) var opening = false
    @Published var current: Replay.ID?
    @Published var message = ""
    var replay: Replay? { replays.first { $0.id == current } }

    func open(_ urls: [URL]) async {
        opening = true
        message = ""
        for url in urls {
            let loaded = await Task.detached { () -> Result<FlightLog,Error> in
                let scoped = url.startAccessingSecurityScopedResource()
                defer { if scoped { url.stopAccessingSecurityScopedResource() } }
                return Result { try FlightLog(path:url.path) }
            }.value
            switch loaded {
            case .success(let run):
                let replay = Replay(run)
                replays.append(replay)
                current = replay.id
            case .failure(let error): message = error.localizedDescription
            }
        }
        opening = false
    }

    func close(_ id: Replay.ID) {
        replay?.pause()
        replays.removeAll { $0.id == id }
        if current == id { current = replays.last?.id }
    }
}

private func color(_ moment: FlightLog.Moment) -> Color {
    moment.kind == FD_ERROR_PEAK ? amber:(moment.kind == FD_SLOW_SOLVE ? violet:dim)
}

struct ReplayFlight: View {
    @ObservedObject var replay: Replay

    var body: some View {
        FlightScreen(readout:replay.run.readout(at:replay.cursor),waiting:"No position or attitude",detail:"The log has neither at this time.") {
            if replay.run.vehicles.count > 1 { VehicleRow(replay:replay) }
            if replay.run.hasReference {
                HStack {
                    TrackingRow(rmse:replay.stats.rmse,peak:replay.stats.peak,note:"flight")
                    Button { replay.pause(); replay.seek(replay.stats.peakTime) } label: {
                        Text("Go to peak").font(.system(size:14)).padding(.horizontal,12).frame(height:36)
                            .background(raised).clipShape(RoundedRectangle(cornerRadius:8))
                    }.disabled(!replay.stats.peakTime.isFinite)
                }
            } else { MissingReference(replay:replay) }
            if !replay.moments.isEmpty { MomentRow(replay:replay) }
            Timeline(replay:replay)
        }
    }
}

private struct VehicleRow: View {
    @ObservedObject var replay: Replay
    var body: some View {
        HStack(spacing:6) {
            ForEach(replay.run.vehicles.indices,id: \.self) { i in
                chip(replay.run.vehicles[i],i == replay.run.vehicle) { replay.select(i) }
            }
        }
    }
}

struct MissingReference: View {
    @ObservedObject var replay: Replay
    @State private var failed = false
    var body: some View {
        VStack(alignment:.leading,spacing:4) {
            label(failed ? "No figure-eight here. It starts on climbing through 1.8 m in offboard mode."
                         : "No position reference in this log, so tracking error is unknown.",13)
            Button("Rebuild the uavlib-ros2 figure-eight") { failed = !replay.rebuildReference() }
                .font(.system(size:14,weight:.medium)).foregroundStyle(ice).frame(minHeight:32)
        }.frame(maxWidth:.infinity,alignment:.leading)
    }
}

private struct MomentRow: View {
    @ObservedObject var replay: Replay
    var body: some View {
        ScrollView(.horizontal,showsIndicators:false) {
            HStack(spacing:6) {
                ForEach(replay.moments.indices,id: \.self) { i in
                    let moment = replay.moments[i]
                    Button { replay.pause(); replay.seek(moment.time) } label: {
                        HStack(spacing:7) {
                            Circle().fill(color(moment)).frame(width:7,height:7)
                            Text(moment.kind == FD_MODE ? moment.label.capitalized:moment.label).font(.system(size:13))
                            mono(clock(moment.time-replay.run.start),11,dim)
                        }.padding(.horizontal,11).frame(height:36).background(raised).clipShape(RoundedRectangle(cornerRadius:8))
                    }
                }
            }
        }
    }
}

private struct Timeline: View {
    @ObservedObject var replay: Replay

    var body: some View {
        VStack(spacing:8) {
            HStack(spacing:8) {
                Button { replay.toggle() } label: {
                    Text(replay.playing ? "Pause":"Play").font(.system(size:14,weight:.semibold))
                        .foregroundStyle(replay.playing ? Color.white:back).frame(width:64,height:36)
                        .background(replay.playing ? raised:ice).clipShape(RoundedRectangle(cornerRadius:8))
                }
                mono(clock(replay.cursor-replay.run.start),15).fixedSize()
                mono("/ "+clock(replay.run.end-replay.run.start),12,dim).fixedSize()
                Spacer(minLength:0)
                ForEach([0.25,1,4],id: \.self) { speed in
                    Button { replay.speed = speed } label: {
                        Text(speed < 1 ? "¼×":"\(Int(speed))×").font(.system(size:14,weight:replay.speed == speed ? .semibold:.regular))
                            .foregroundStyle(replay.speed == speed ? Color.white:dim).frame(width:34,height:36)
                            .background(replay.speed == speed ? raised:Color.clear).clipShape(RoundedRectangle(cornerRadius:8))
                    }.accessibilityLabel("Play at \(speed) times speed")
                }
            }
            GeometryReader { g in strip(Double(g.size.width),Double(g.size.height)) }.frame(height:44)
        }.padding(12).background(panel).clipShape(RoundedRectangle(cornerRadius:16))
    }

    private func strip(_ w: Double,_ h: Double) -> some View {
        let first = replay.run.start, length = max(0.001,replay.run.end-first)
        func x(_ t: Double) -> Double { min(1,max(0,(t-first)/length))*w }
        return ZStack(alignment:.topLeading) {
            Rectangle().fill(raised).frame(width:max(1,x(replay.end)-x(replay.from)),height:h-10).offset(x:x(replay.from),y:10)
            curve(x,h).stroke(dim,lineWidth:1.2)
            ForEach(replay.moments.indices,id: \.self) { i in
                let at = x(replay.moments[i].time)
                Path { p in
                    p.move(to:CGPoint(x:at-4,y:0))
                    p.addLine(to:CGPoint(x:at+4,y:0))
                    p.addLine(to:CGPoint(x:at,y:7))
                }.fill(color(replay.moments[i]))
            }
            Rectangle().fill(.white).frame(width:2,height:h).offset(x:x(replay.cursor)-1)
        }
        .frame(width:w,height:h,alignment:.topLeading).contentShape(Rectangle())
        .gesture(DragGesture(minimumDistance:0).onChanged { v in
            replay.pause()
            replay.seek(first+Double(v.location.x)/w*length)
        })
        .accessibilityElement()
        .accessibilityLabel("Time in flight")
        .accessibilityValue(clock(replay.cursor-first))
        .accessibilityAdjustableAction { replay.seek(replay.cursor+($0 == .increment ? 1:-1)) }
    }

    private func curve(_ x: (Double) -> Double,_ h: Double) -> Path {
        let values = replay.overview.map(\.value)
        let low = min(0,values.min() ?? 0), high = max(values.max() ?? 1,low+0.1)
        return Path { p in
            for (i,s) in replay.overview.enumerated() {
                let point = CGPoint(x:x(s.time),y:h-3-(s.value-low)/(high-low)*(h-18))
                if i == 0 { p.move(to:point) } else { p.addLine(to:point) }
            }
        }
    }
}

struct ReplaySignals: View {
    @ObservedObject var replay: Replay
    @State private var browsing = false
    private var run: FlightLog { replay.run }

    var body: some View {
        ScrollView {
            VStack(spacing:12) {
                HStack {
                    if run.hasReference {
                        let stats = run.stats(from:replay.from,to:replay.end)
                        TrackingRow(rmse:stats.rmse,peak:stats.peak,note:"\(replay.seconds) s")
                    } else { MissingReference(replay:replay) }
                    Button(browsing ? "Done":"Signals") { browsing.toggle() }.foregroundStyle(ice).frame(height:44)
                }
                Scope(traces:traces,end:replay.end,seconds:$replay.seconds,lag:replay.lag) { replay.pause() }
                if browsing { picker }
                Timeline(replay:replay)
            }.padding(.horizontal,16).padding(.bottom,20)
        }
    }

    private var traces: [Trace] {
        replay.signals.map { i in
            Trace(name:FlightLog.signals[i].name,unit:FlightLog.signals[i].unit,
                  points:run.curve(i,from:replay.from,to:replay.end))
        }
    }

    // Signals that the log does not have are left out.
    private var picker: some View {
        let available = run.available
        return SignalPicker(keys:available.map { FlightLog.signals[$0].name },
                            selection:replay.signals.map { FlightLog.signals[$0].name }) { name in
            guard let i = available.first(where:{ FlightLog.signals[$0].name == name }) else { return }
            if let at = replay.signals.firstIndex(of:i) { replay.signals.remove(at:at) }
            else if replay.signals.count < 4 { replay.signals.append(i) }
        }
    }
}
#endif
