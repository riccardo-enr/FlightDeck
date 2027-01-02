import SwiftUI
import Foundation

#if os(iOS)
import SwiftData
#endif

@main struct FlightDeck: App {
    var body: some Scene {
        WindowGroup { Deck() }
        #if os(iOS)
        .modelContainer(for:StudioLayout.self)
        #endif
    }
}

// The colours of the Linux app. See linux/qml/Theme.qml.
let back = Color(red:0.043,green:0.051,blue:0.063)
let panel = Color(red:0.067,green:0.078,blue:0.094)
let raised = Color(red:0.106,green:0.125,blue:0.153)
let line = Color(red:0.149,green:0.173,blue:0.204)
let dim = Color(red:0.60,green:0.64,blue:0.69)
let ice = Color(red:0.298,green:0.788,blue:0.941)
let amber = Color(red:1,green:0.698,blue:0.141)
let violet = Color(red:0.706,green:0.549,blue:1)
let mint = Color(red:0.357,green:0.839,blue:0.627)

func num(_ x:Double)->String {
    guard x.isFinite, abs(x) < Double(Int.max)/11 else { return "—" }
    let v = Int((abs(x)*10).rounded())
    return (x < -0.05 ? "−" : "") + "\(v/10).\(v%10)"
}
func clock(_ seconds: Double) -> String {
    let v = Int((max(0,seconds)*10).rounded())
    return "\(v/600):\(v/100%6)\(v/10%10).\(v%10)"
}
func mono(_ s:String,_ size:CGFloat = 12,_ color:Color = .white)->some View {
    Text(s).font(.system(size:size,weight:.medium,design:.monospaced)).foregroundStyle(color)
}
func label(_ s: String,_ size: CGFloat = 12) -> some View {
    Text(s).font(.system(size:size)).foregroundStyle(dim)
}
func segment(_ path:inout Path,_ x:Double,_ y:Double,_ a:Double,_ b:Double) {
    path.move(to:CGPoint(x:x,y:y))
    path.addLine(to:CGPoint(x:a,y:b))
}

struct Horizon:View {
    var roll:Double
    var pitch:Double
    var size = 92.0
    var body:some View {
        let r = size/2
        let perDegree = r/32
        ZStack {
            ZStack {
                LinearGradient(colors:[Color(red:0.06,green:0.36,blue:0.62),Color(red:0.2,green:0.66,blue:0.9)],startPoint:.top,endPoint:.bottom)
                    .frame(width:size*3,height:size*2).offset(y:-size)
                LinearGradient(colors:[Color(red:0.36,green:0.40,blue:0.45),Color(red:0.17,green:0.2,blue:0.24)],startPoint:.top,endPoint:.bottom)
                    .frame(width:size*3,height:size*2).offset(y:size)
                Rectangle().fill(.white).frame(width:size*3,height:1.5)
                ForEach([-20,-10,10,20],id: \.self) { i in
                    Rectangle().fill(.white).frame(width:i%20 == 0 ? r*0.6:r*0.36,height:1).offset(y:Double(-i)*perDegree)
                }
            }.frame(width:size*3,height:size*4).offset(y:max(-45,min(45,pitch))*perDegree).rotationEffect(.degrees(-roll))
                .frame(width:size,height:size).clipShape(Circle())
            Path { p in
                segment(&p,r*0.35,r,r*0.75,r)
                segment(&p,r*1.25,r,r*1.65,r)
            }.stroke(amber,lineWidth:3)
            Circle().fill(amber).frame(width:4,height:4)
        }.frame(width:size,height:size)
    }
}

struct Deck:View {
    @State private var t = 0.0
    @State private var paused = false
    @State private var tab = 0
    @State private var pick = WorkspaceSelection(names:["Tracking error","Solver time","NMPC cost"])
    @State private var lag = 0.0
    @State private var showSources = false
    #if os(iOS)
    @State private var source = Source.simulation
    @State private var rosPick = WorkspaceSelection(names:[])
    @State private var mavPick = WorkspaceSelection(names:[])
    @StateObject private var link = BridgeLink()
    @StateObject private var listener = MAVListener()
    @StateObject private var book = LogBook()
    private var simulating: Bool { source == .simulation }
    #else
    private var simulating: Bool { true }
    #endif
    private let tabs = [("Flight",0),("Signals",2),("Compare",7)]

    var body:some View {
        ZStack {
            back.ignoresSafeArea()
            VStack(spacing:0) {
                header
                screen.frame(maxWidth:.infinity,maxHeight:.infinity)
                tabBar
            }
        }.foregroundStyle(.white).buttonStyle(.plain).preferredColorScheme(.dark)
        .sheet(isPresented:$showSources) { sources }
        .task {
            while !Task.isCancelled {
                try? await Task.sleep(nanoseconds:100_000_000)
                if simulating && !paused && !showSources { t += 0.1 }
            }
        }
        #if os(iOS) && targetEnvironment(simulator)
        .task { await openForScreenshots() }
        #endif
    }

    private var header: some View {
        HStack(spacing:10) {
            Button { showSources = true } label: {
                HStack(spacing:9) {
                    Circle().fill(sourceColor).frame(width:8,height:8)
                    Text(sourceName).font(.system(size:18,weight:.bold))
                    Text("▾").foregroundStyle(dim)
                }.frame(height:44).contentShape(Rectangle())
            }.accessibilityLabel("Source: "+sourceName)
            Spacer()
            if simulating {
                Button { paused.toggle(); if !paused { lag = 0 } } label: {
                    Text(paused ? "Play":"Pause").font(.system(size:14,weight:.semibold))
                        .foregroundStyle(paused ? back:Color.white)
                        .padding(.horizontal,16).frame(height:34)
                        .background(paused ? ice:raised).clipShape(RoundedRectangle(cornerRadius:8))
                }
            }
        }.padding(.horizontal,16).frame(height:52)
    }

    private var tabBar: some View {
        HStack(spacing:0) {
            ForEach(0..<3,id: \.self) { i in
                Button { tab = i } label:{
                    VStack(spacing:4) {
                        Glyph(index:tabs[i].1)
                        Text(tabs[i].0).font(.system(size:11,weight:.medium))
                    }.frame(maxWidth:.infinity).frame(height:56).foregroundStyle(tab == i ? ice:dim).contentShape(Rectangle())
                }
            }
        }.background(panel)
    }

    @ViewBuilder private var simulation: some View {
        if tab == 0 {
            FlightScreen(readout:simulated(t-lag)) {
                let errors = (0...100).map { errorCM(t-lag-Double($0)/10) }
                TrackingRow(rmse:sqrt(errors.reduce(0.0) { $0+$1*$1 }/101),peak:errors.max() ?? 0,note:"last 10 s")
            }
        } else {
            ScrollView {
                Analysis(t:t,paused:$paused,lag:$lag,pick:$pick).padding(.horizontal,16).padding(.bottom,20)
            }
        }
    }

    private func simulated(_ s: Double) -> Readout {
        var r = Readout()
        r.status = [.init(name:"Mode",value:"Offboard"), .init(name:"Battery",value:"84%"),
                    .init(name:"GPS",value:"3D · 18 sats"), .init(name:"Link",value:"\(Int(15+4*sin(s))) ms")]
        let scene = FlightScene.simulation(s)
        r.altitude = scene.drone.y+4
        r.speed = 5.2+cos(s*0.5)
        r.heading = scene.yaw < 0 ? scene.yaw+360:scene.yaw
        r.roll = scene.roll
        r.pitch = scene.pitch
        r.scene = scene
        return r
    }

    #if os(iOS)
    private var sourceName: String {
        switch source {
        case .simulation: return "Simulation"
        case .ros: return "ROS 2"
        case .mavlink: return "MAVLink"
        case .log: return book.replay?.run.name ?? "Logs"
        }
    }
    private var sourceColor: Color {
        switch source {
        case .simulation: return violet
        case .ros: return link.sample == nil ? amber:mint
        case .mavlink: return listener.telemetry.receiving ? mint:amber
        case .log: return ice
        }
    }
    private var sources: some View {
        SourcesView(source:$source,link:link,listener:listener,book:book)
    }

    @ViewBuilder private var screen: some View {
        if tab == 2 {
            CompareScreen(book:book) { showSources = true }
        } else {
            switch source {
            case .simulation: simulation
            case .ros:
                if tab == 0 {
                    FlightScreen(readout:link.readout,waiting:"Waiting for ROS 2",detail:link.status) { EmptyView() }
                } else {
                    ScrollView {
                        LiveStudio(source:"ROS 2",log:link.log,keys:link.fieldNames,pick:$rosPick) { link.select($0) }
                            .padding(.horizontal,16).padding(.bottom,20)
                    }
                }
            case .mavlink:
                if tab == 0 {
                    FlightScreen(readout:listener.telemetry.readout,waiting:"Listening for MAVLink",detail:listener.status+"\nFlightDeck never sends anything back.") { EmptyView() }
                } else {
                    ScrollView {
                        LiveStudio(source:"MAVLink",log:listener.telemetry.log,keys:listener.telemetry.log.streams.keys.sorted(),pick:$mavPick)
                            .padding(.horizontal,16).padding(.bottom,20)
                    }
                }
            case .log:
                if let replay = book.replay {
                    if tab == 0 { ReplayFlight(replay:replay).id(replay.id) }
                    else { ReplaySignals(replay:replay).id(replay.id) }
                } else {
                    Notice(title:"No log open",detail:"Open a PX4 .ulg or MAVLink .tlog file to replay it.",action:"Open a log") { showSources = true }
                }
            }
        }
    }

    #if targetEnvironment(simulator)
    // Lets Tests/screenshots.sh reach every screen without touching it.
    private func openForScreenshots() async {
        let env = ProcessInfo.processInfo.environment
        defer {
            let opened = FileManager.default.temporaryDirectory.appendingPathComponent("screen-opened")
            try? Data().write(to:opened) // the script checks for this
        }
        tab = Int(env["FLIGHTDECK_TAB"] ?? "") ?? 0
        showSources = env["FLIGHTDECK_SOURCES"] != nil
        if let port = env["FLIGHTDECK_MAVLINK"] {
            listener.start(port:port,systemID:"1")
            source = .mavlink
        }
        if env["FLIGHTDECK_CHECK_MAVLINK"] != nil {
            await checkMAVLinkForScreenshots()
            return
        }
        guard let paths = env["FLIGHTDECK_OPEN"] else { return }
        await book.open(paths.split(separator:":").map { URL(fileURLWithPath:String($0)) })
        source = .log
        if let replay = book.replay, let time = replay.stats.peakTime.isFinite ? replay.stats.peakTime:nil { replay.seek(time) }
    }

    private func checkMAVLinkForScreenshots() async {
        let directory = FileManager.default.temporaryDirectory
        var sawTelemetry = false
        for _ in 0..<150 {
            do { try await Task.sleep(for:.milliseconds(200)) } catch { return }
            let telemetry = listener.telemetry
            let readout = telemetry.readout
            if !sawTelemetry, readout.scene != nil,
               telemetry.battery != nil, telemetry.mode != nil, telemetry.gps != nil {
                sawTelemetry = true
                try? Data().write(to:directory.appendingPathComponent("mavlink-live"))
            }
            if sawTelemetry, listener.active, !telemetry.receiving,
               telemetry.attitude == nil, telemetry.position == nil,
               readout.status.isEmpty, readout.scene == nil, telemetry.trail.points.isEmpty {
                try? Data().write(to:directory.appendingPathComponent("mavlink-expired"))
                return
            }
        }
    }
    #endif
    #else
    private let sourceName = "Simulation"
    private let sourceColor = violet
    private var sources: some View {
        ZStack {
            back.ignoresSafeArea()
            VStack(spacing:16) {
                Text("Sources").font(.title2.bold())
                Text("Live ROS 2 and MAVLink, and flight logs, need the iPhone app. This preview runs the simulation only.").foregroundStyle(dim)
                Button("Done") { showSources = false }.foregroundStyle(ice)
            }.padding(24)
        }.foregroundStyle(.white).preferredColorScheme(.dark)
    }
    @ViewBuilder private var screen: some View {
        if tab == 2 {
            Notice(title:"Compare flights",detail:"Comparing flight logs needs the iPhone app.",action:"",run:{})
        } else { simulation }
    }
    #endif
}

struct Notice: View {
    let title, detail, action: String
    let run: () -> Void
    var body: some View {
        VStack(spacing:12) {
            Text(title).font(.title2.bold())
            Text(detail).font(.system(size:15)).foregroundStyle(dim).multilineTextAlignment(.center)
            if !action.isEmpty {
                Button(action:run) {
                    Text(action).font(.system(size:15,weight:.semibold)).foregroundStyle(back)
                        .padding(.horizontal,20).frame(height:44)
                        .background(ice).clipShape(RoundedRectangle(cornerRadius:9))
                }.padding(.top,6)
            }
        }.padding(28)
    }
}

// The same for every source: status, the 3D view with its instruments, then what the source adds.
struct FlightScreen<Extra: View>: View {
    let readout: Readout
    var waiting = ""
    var detail = ""
    @ViewBuilder let extra: () -> Extra

    var body: some View {
        VStack(spacing:12) {
            if !readout.status.isEmpty { StatusStrip(items:readout.status) }
            if let scene = readout.scene {
                FlightViewer(scene:scene,readout:readout)
            } else if readout.altitude != nil || readout.roll != nil {
                // Attitude without position, or the other way round.
                VStack {
                    Spacer()
                    label("No 3D view without both position and attitude",14)
                    Spacer()
                    Instruments(readout:readout)
                }.padding(14).frame(maxWidth:.infinity).background(panel).clipShape(RoundedRectangle(cornerRadius:16))
            } else {
                Spacer()
                Notice(title:waiting,detail:detail,action:"",run:{})
                Spacer()
            }
            extra()
        }.padding(.horizontal,16).padding(.bottom,12)
    }
}

struct StatusStrip: View {
    let items: [Readout.Status]
    private var row: some View {
        HStack(spacing:14) {
            ForEach(0..<items.count,id: \.self) { i in
                HStack(spacing:6) {
                    label(items[i].name,13)
                    Text(items[i].value).font(.system(size:13,weight:.semibold)).foregroundStyle(items[i].warn ? amber:Color.white)
                }
            }
        }
    }
    var body: some View {
        #if os(iOS)
        ScrollView(.horizontal,showsIndicators:false) { row }.frame(height:22)
        #else
        row
        #endif
    }
}

struct Instruments: View {
    let readout: Readout
    private func figure(_ name: String,_ value: Double?,_ unit: String) -> some View {
        VStack(alignment:.leading,spacing:1) {
            label(name,11)
            mono(value.map { num($0)+unit } ?? "—",15)
        }.frame(width:78,alignment:.leading)
    }
    var body: some View {
        HStack(spacing:14) {
            Horizon(roll:readout.roll ?? 0,pitch:readout.pitch ?? 0,size:78).opacity(readout.roll == nil ? 0.25:1)
            VStack(alignment:.leading,spacing:8) {
                HStack(spacing:0) {
                    figure("Altitude",readout.altitude," m")
                    figure("Speed",readout.speed," m/s")
                    figure("Heading",readout.heading,"°")
                }
                HStack(spacing:0) {
                    figure("Roll",readout.roll,"°")
                    figure("Pitch",readout.pitch,"°")
                }
            }
            Spacer()
        }
    }
}

struct TrackingRow: View {
    let rmse, peak: Double
    let note: String
    var body: some View {
        HStack(spacing:22) {
            VStack(alignment:.leading,spacing:1) {
                label("Tracking RMSE, "+note)
                mono(num(rmse)+" cm",20)
            }
            VStack(alignment:.leading,spacing:1) {
                label("Peak error")
                mono(num(peak)+" cm",20)
            }
            Spacer()
        }
    }
}

struct Glyph:View {
    let index:Int
    var body:some View {
        Path { p in
            func arc(_ x:Double,_ y:Double,_ r:Double,_ start:Double,_ end:Double) {
                for i in 0...32 {
                    let a = (start+(end-start)*Double(i)/32)*Double.pi/180
                    let q = CGPoint(x:x+r*cos(a),y:y+r*sin(a))
                    if i == 0 { p.move(to:q) } else { p.addLine(to:q) }
                }
            }
            switch index {
            case 0:
                arc(12,13,10,145,395)
                segment(&p,4,19,20,19)
                segment(&p,11,15,17,8)
                arc(11,15,1,0,360)
            case 1:
                for s in [-1.0,1.0] {
                    let x = 12+s*9
                    segment(&p,12,2,x,7)
                    segment(&p,x,7,x,17)
                    segment(&p,x,17,12,22)
                    segment(&p,x,7,12,12)
                }
                segment(&p,12,12,12,22)
            case 2:
                let ys = [13.0,13,4,20,9,13,13]
                for i in 0..<6 { segment(&p,Double(i)*4,ys[i],Double(i+1)*4,ys[i+1]) }
            case 3:
                segment(&p,1,6,21,6)
                segment(&p,1,18,21,18)
                for x in [1.0,21] { segment(&p,x,6,x,18) }
                for i in 4...16 { segment(&p,Double(i),8.5,Double(i),15.5) }
                segment(&p,23,10,23,14)
            case 4:
                for r in [6.0,10] {
                    arc(12,10,r,-42,42)
                    arc(12,10,r,138,222)
                }
                arc(12,10,2,0,360)
                segment(&p,12,12,12,22)
            case 5:
                arc(12,12,8,0,360)
                arc(12,12,3,0,360)
                for x in [0.0,19] {
                    segment(&p,x,12,x+5,12)
                    segment(&p,12,x,12,x+5)
                }
            case 7:
                arc(8.5,12,6.5,0,360)
                arc(15.5,12,6.5,0,360)
            default:
                for r in [1.0,6,10,14] { arc(12,19,r,222,318) }
            }
        }.stroke(style:StrokeStyle(lineWidth:1.8,lineCap:.round)).frame(width:22,height:22)
    }
}
