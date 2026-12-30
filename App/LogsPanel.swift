#if os(iOS)
import SwiftUI
import UniformTypeIdentifiers
import FlightDeckCore

// Keeps opened logs while the sheet is closed.
@MainActor final class LogBook: ObservableObject {
    static let shared = LogBook()
    @Published private(set) var runs = [FlightLog]()
    @Published private(set) var opening = false
    @Published var current = 0
    @Published var message = ""

    func open(_ urls: [URL]) {
        opening = true
        message = ""
        Task {
            for url in urls {
                let loaded = await Task.detached { () -> Result<FlightLog,Error> in
                    let scoped = url.startAccessingSecurityScopedResource()
                    defer { if scoped { url.stopAccessingSecurityScopedResource() } }
                    return Result { try FlightLog(path:url.path) }
                }.value
                switch loaded {
                case .success(let run):
                    runs.append(run)
                    current = runs.count-1
                case .failure(let error): message = error.localizedDescription
                }
            }
            opening = false
        }
    }

    func close(_ index: Int) {
        runs.remove(at:index)
        if current > index || current == runs.count { current = max(0,current-1) }
    }
}

struct LogsPanel: View {
    @ObservedObject private var book = LogBook.shared
    @State private var picking = false

    var body: some View {
        VStack(spacing:16) {
            mono("PX4 .ULG  /  MAVLINK .TLOG",13,ice)
            ForEach(book.runs.indices,id: \.self) { i in
                HStack {
                    Button { book.current = i } label: {
                        Text(book.runs[i].name).lineLimit(1).truncationMode(.middle)
                            .foregroundStyle(i == book.current ? ice:dim)
                            .frame(maxWidth:.infinity,minHeight:44,alignment:.leading).contentShape(Rectangle())
                    }
                    Button { book.close(i) } label: {
                        Image(systemName:"xmark").foregroundStyle(dim).frame(width:44,height:44)
                    }.accessibilityLabel("Close "+book.runs[i].name)
                }
            }
            Button(book.opening ? "Opening…":"Open logs") { picking = true }
                .buttonStyle(.borderedProminent).disabled(book.opening)
            if !book.message.isEmpty { Text(book.message).foregroundStyle(amber) }
            if book.runs.indices.contains(book.current) {
                let run = book.runs[book.current]
                LogReplay(run:run,others:book.runs.filter { $0 !== run }).id(ObjectIdentifier(run))
            } else {
                Text("Replay a flight from Files, see its tracking error, and compare it with another flight.")
                    .foregroundStyle(dim)
            }
        }
        .fileImporter(isPresented:$picking,allowedContentTypes:[.data],allowsMultipleSelection:true) { result in
            switch result {
            case .success(let urls): book.open(urls)
            case .failure(let error): book.message = error.localizedDescription
            }
        }
    }
}

private func clock(_ seconds: Double) -> String {
    let tenths = Int((max(0,seconds)*10).rounded())
    return String(format:"%d:%02d.%d",tenths/600,tenths/10%60,tenths%10)
}

private struct LogReplay: View {
    let run: FlightLog
    let others: [FlightLog]
    @State private var vehicle: Int
    @State private var signals: [Int]
    @State private var end: Double
    @State private var seconds = 10
    @State private var lag = 0.0
    @State private var browsing = false
    @State private var note = ""

    init(run: FlightLog, others: [FlightLog]) {
        self.run = run
        self.others = others
        _vehicle = State(initialValue:run.vehicle)
        _signals = State(initialValue:Array(run.available.prefix(3)))
        _end = State(initialValue:min(run.end,run.start+10))
    }

    private var from: Double { end-Double(seconds) }
    private var cursor: Double { end-lag }

    private func show(_ time: Double) {
        end = min(run.end,time+Double(seconds)/2)
        lag = end-time
    }

    var body: some View {
        VStack(spacing:14) {
            if run.vehicles.count > 1 { vehicles }
            if run.hasReference { tracking } else { missingReference }
            HStack {
                mono(clock(cursor-run.start),13,ice)
                if run.end > run.start {
                    Slider(value:$end,in:run.start...run.end).accessibilityLabel("Time in flight")
                }
                mono(clock(run.end-run.start),13,dim)
            }
            Scope(traces:traces,end:end,seconds:$seconds,lag:$lag) {}
            Button(browsing ? "Hide signals":"Choose signals") { browsing.toggle() }.foregroundStyle(ice)
            if browsing { picker }
            readings
            if let scene = run.scene(at:cursor,seconds:20) { FlightViewer(scene:scene,live:true) }
            moments
            if !others.isEmpty { LogComparison(run:run,others:others,from:from,to:end) }
        }
    }

    private var vehicles: some View {
        HStack(spacing:6) {
            ForEach(run.vehicles.indices,id: \.self) { i in
                chip(run.vehicles[i],i == vehicle) {
                    run.select(i)
                    vehicle = i
                    signals = Array(run.available.prefix(3))
                    end = min(run.end,run.start+Double(seconds))
                    lag = 0
                    note = ""
                }
            }
        }
    }

    private var tracking: some View {
        let stats = run.stats(from:from,to:end)
        return HStack {
            mono("TRACKING, \(seconds) S SHOWN",10,dim)
            Spacer()
            mono("RMSE "+num(stats.rmse)+" cm",12,ice)
            mono("PEAK "+num(stats.peak)+" cm",12,amber)
        }
    }

    private var missingReference: some View {
        VStack(alignment:.leading,spacing:8) {
            Text("This log has no position reference, so tracking error is unknown.").foregroundStyle(dim)
            Button("Rebuild the uavlib-ros2 figure-eight") {
                if run.rebuildReference() { signals = Array(run.available.prefix(3)) }
                else { note = "The figure-eight starts when the vehicle climbs through 1.8 m in offboard mode. This flight never did." }
            }.foregroundStyle(ice)
            if !note.isEmpty { Text(note).foregroundStyle(amber) }
        }.font(.subheadline).frame(maxWidth:.infinity,alignment:.leading)
    }

    private var traces: [Trace] {
        signals.map { i in
            Trace(name:FlightLog.signals[i].name,unit:FlightLog.signals[i].unit,
                  points:run.curve(i,from:from,to:end))
        }
    }

    private var picker: some View {
        let available = run.available
        return SignalPicker(keys:available.map { FlightLog.signals[$0].name },
                            selection:signals.map { FlightLog.signals[$0].name }) { name in
            guard let i = available.first(where:{ FlightLog.signals[$0].name == name }) else { return }
            if let at = signals.firstIndex(of:i) { signals.remove(at:at) }
            else if signals.count < 4 { signals.append(i) }
        }
    }

    private var readings: some View {
        let rows = run.readings(at:cursor)
        return VStack(spacing:12) {
            ForEach(rows.indices,id: \.self) { i in
                HStack {
                    Text(rows[i].0).font(.system(size:15))
                    Spacer()
                    mono(rows[i].1,14,ice)
                }
            }
        }.padding().background(Color.black.opacity(0.25)).clipShape(RoundedRectangle(cornerRadius:16))
    }

    private var moments: some View {
        let list = run.moments
        return VStack(alignment:.leading,spacing:0) {
            Text("Moments").font(.headline)
            if list.isEmpty { Text("No error peaks, mode changes or gaps.").foregroundStyle(dim).padding(.top,6) }
            ForEach(list.indices,id: \.self) { i in
                Button { show(list[i].time) } label: {
                    HStack {
                        Circle().fill(list[i].notable ? amber:dim).frame(width:7,height:7)
                        Text(list[i].label).font(.system(size:15))
                        Spacer()
                        mono(clock(list[i].time-run.start),12,dim)
                    }.frame(minHeight:44).contentShape(Rectangle())
                }.buttonStyle(.plain)
            }
        }.frame(maxWidth:.infinity,alignment:.leading)
    }
}

private struct LogComparison: View {
    let run: FlightLog
    let others: [FlightLog]
    let from, to: Double
    @State private var result: (String,FlightLog.Match)?
    @State private var problem = ""

    var body: some View {
        VStack(alignment:.leading,spacing:10) {
            Text("Compare").font(.headline)
            Text("Finds where another flight follows the reference shown above.").font(.subheadline).foregroundStyle(dim)
            ForEach(others.indices,id: \.self) { i in
                Button("Compare with "+others[i].name) { compare(others[i]) }.foregroundStyle(ice).frame(minHeight:36)
            }
            if !problem.isEmpty { Text(problem).foregroundStyle(amber) }
            if let result { table(result.0,result.1) }
        }.frame(maxWidth:.infinity,alignment:.leading)
        // An old result would not describe the segment now shown.
        .onChange(of:to) { _,_ in clear() }
        .onChange(of:from) { _,_ in clear() }
    }

    private func clear() { result = nil; problem = "" }

    private func compare(_ other: FlightLog) {
        clear()
        do { result = (other.name,try run.match(from:from,to:to,with:other)) }
        catch { problem = error.localizedDescription }
    }

    private func headline(_ m: FlightLog.Match) -> String {
        guard m.a.rmse.isFinite, m.b.rmse.isFinite else { return "Matched, but there is no tracking error to compare" }
        if abs(m.a.rmse-m.b.rmse) < 0.05 { return "Both flights track equally well" }
        return (m.a.rmse < m.b.rmse ? "This flight" : "The other flight")+" tracks better"
    }

    private func table(_ name: String, _ m: FlightLog.Match) -> some View {
        let rows: [(String,Double,Double)] = [
            ("RMSE",m.a.rmse,m.b.rmse), ("Horizontal",m.a.rmseXY,m.b.rmseXY),
            ("Vertical",m.a.rmseZ,m.b.rmseZ), ("Peak",m.a.peak,m.b.peak)]
        return VStack(alignment:.leading,spacing:8) {
            Text(headline(m)).font(.title3.bold())
            row("cm","This","Other",dim)
            ForEach(rows.indices,id: \.self) { i in row(rows[i].0,num(rows[i].1),num(rows[i].2),.white) }
            Text("Matched with "+name+". The references differ by "+num(m.residual*100)+" cm on average.")
                .font(.caption).foregroundStyle(dim)
        }.padding().background(Color.black.opacity(0.25)).clipShape(RoundedRectangle(cornerRadius:16))
    }

    private func row(_ title: String, _ a: String, _ b: String, _ color: Color) -> some View {
        HStack {
            Text(title).font(.system(size:15)).foregroundStyle(color)
            Spacer()
            mono(a,14,color).frame(width:80,alignment:.trailing)
            mono(b,14,color).frame(width:80,alignment:.trailing)
        }
    }
}
#endif
