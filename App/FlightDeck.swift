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

let ice = Color(red:0.22,green:0.86,blue:1)
let dim = Color(red:0.57,green:0.65,blue:0.73)
let panel = Color(red:0.065,green:0.094,blue:0.13)
let amber = Color(red:1,green:0.67,blue:0.19)
let mint = Color(red:0.31,green:0.91,blue:0.67)

func num(_ x:Double)->String {
    guard x.isFinite, abs(x) < Double(Int.max)/11 else { return "—" }
    let v = Int((abs(x)*10).rounded())
    return (x < -0.05 ? "−" : "") + "\(v/10).\(v%10)"
}
func mono(_ s:String,_ size:CGFloat = 12,_ color:Color = .white)->some View {
    Text(s).font(.system(size:size,weight:.semibold,design:.monospaced)).foregroundStyle(color)
}
func segment(_ path:inout Path,_ x:Double,_ y:Double,_ a:Double,_ b:Double) {
    path.move(to:CGPoint(x:x,y:y))
    path.addLine(to:CGPoint(x:a,y:b))
}

struct Horizon:View {
    var roll:Double
    var pitch:Double
    var body:some View {
        ZStack {
            Circle().fill(panel)
            ZStack {
                LinearGradient(colors:[Color(red:0.02,green:0.24,blue:0.52),Color(red:0.14,green:0.66,blue:0.93)],startPoint:.top,endPoint:.bottom)
                    .frame(width:420,height:220).offset(y:-110)
                LinearGradient(colors:[Color(red:0.28,green:0.34,blue:0.4),Color(red:0.08,green:0.105,blue:0.15)],startPoint:.top,endPoint:.bottom)
                    .frame(width:420,height:220).offset(y:110)
                Path { p in segment(&p,0,220,440,220) }.stroke(Color.white,lineWidth:2).frame(width:440,height:440)
                ForEach(-4..<5,id: \.self) { i in
                    if i != 0 {
                        HStack(spacing:6) {
                            if i%2 == 0 { mono("\(abs(i)*5)",11) }
                            Rectangle().fill(.white).frame(width:i%2 == 0 ? 56:26,height:1.5)
                            if i%2 == 0 { mono("\(abs(i)*5)",11) }
                        }.offset(y:Double(-i*21))
                    }
                }
            }.frame(width:440,height:440).offset(y:pitch*4.2).rotationEffect(.degrees(-roll))
                .frame(width:258,height:258).clipShape(Circle())
            Circle().stroke(dim.opacity(0.5),lineWidth:1).frame(width:262,height:262)
            Path { p in
                for i in -30...30 {
                    let a = Double(i)*Double.pi/60
                    let r:Double = i%5 == 0 ? 133:140
                    segment(&p,146+sin(a)*r,146-cos(a)*r,146+sin(a)*144,146-cos(a)*144)
                }
            }.stroke(dim,lineWidth:1.4)
            Path { p in
                for i in [-60,-45,-30,-20,-10,10,20,30,45,60] {
                    let a = Double(i)*Double.pi/180
                    let r:Double = i%30 == 0 ? 109:117
                    segment(&p,146+sin(a)*r,146-cos(a)*r,146+sin(a)*125,146-cos(a)*125)
                }
            }.stroke(.white,lineWidth:2)
            Path { p in
                p.move(to:CGPoint(x:139,y:21))
                p.addLine(to:CGPoint(x:153,y:21))
                p.addLine(to:CGPoint(x:146,y:32))
            }.fill(amber)
            Path { p in
                for s in [-1.0,1.0] {
                    segment(&p,146+s*87,146,146+s*35,146)
                    segment(&p,146+s*35,144,146+s*35,159)
                }
            }.stroke(amber,lineWidth:5)
            Circle().fill(amber).frame(width:9,height:9)
        }.frame(width:292,height:292)
    }
}

struct Deck:View {
    @State var t = 0.0
    @State var paused = false
    @State var tab = 0
    @State var pick = WorkspaceSelection(names:["Tracking error","Solver time","NMPC cost"])
    @State var lag = 0.0
    @State private var showBridge = false
    let names = ["Dashboard","Trajectory","Studio"]

    var roll:Double { 12+7*sin(t*0.42) }
    var pitch:Double { 4+3*sin(t*0.65) }
    var body:some View {
        ZStack {
            Color(red:0.025,green:0.042,blue:0.067).ignoresSafeArea()
            VStack(spacing:0) {
                HStack(spacing:9) {
                    Image(systemName:"paperplane.fill").font(.title2).foregroundStyle(ice)
                    Text("FlightDeck").font(.system(size:24,weight:.bold))
                    Spacer()
                    Button { showBridge = true } label: {
                        Glyph(index:6).foregroundStyle(ice).frame(width:40,height:44)
                    }.accessibilityLabel("Telemetry connections")
                    Button { paused.toggle(); if !paused { lag = 0 } } label:{
                        HStack(spacing:7) {
                            Circle().fill(paused ? amber:ice).frame(width:6,height:6)
                            mono(paused ? "PAUSED":"SIM",12,paused ? amber:ice)
                            Image(systemName:paused ? "play.fill":"pause.fill").font(.caption)
                        }.padding(.horizontal,13).frame(height:34).background(panel).clipShape(Capsule())
                    }
                }.padding(.horizontal,20).frame(height:58)
                ScrollView {
                    VStack(spacing:15) {
                        if tab == 0 { dashboard }
                        else if tab == 1 { Track(t:t-lag) }
                        else { Analysis(t:t,paused:$paused,lag:$lag,pick:$pick) }
                    }.padding(.horizontal,16).padding(.bottom,20)
                }
                HStack(spacing:0) {
                    ForEach(0..<3,id: \.self) { i in
                        Button { tab = i } label:{
                            VStack(spacing:5) {
                                Glyph(index:i)
                                Text(names[i]).font(.system(size:12,weight:.medium))
                            }.frame(maxWidth:.infinity).frame(height:65).foregroundStyle(tab == i ? ice:dim)
                        }
                    }
                }.background(panel)
            }
        }.foregroundStyle(.white).buttonStyle(.plain).preferredColorScheme(.dark)
        .sheet(isPresented:$showBridge) { BridgeView() }
        .task {
            while !Task.isCancelled {
                try? await Task.sleep(nanoseconds:100_000_000)
                if !paused && !showBridge { t += 0.1 }
            }
        }
    }
    var dashboard:some View {
        VStack(spacing:13) {
            HStack {
                Image(systemName:"location.fill").foregroundStyle(ice)
                mono("OFFBOARD",13,ice)
                Spacer()
                mono("T+ \(clock)",13,dim)
                Spacer()
                Glyph(index:3).foregroundStyle(mint)
                mono("84%",14)
            }.padding(.horizontal,8).frame(height:34)
            Horizon(roll:roll,pitch:pitch)
            HStack {
                mono("ROLL",11,dim)
                mono(num(roll)+"°",15)
                Spacer()
                mono("PITCH",11,dim)
                mono(num(pitch)+"°",15)
            }.frame(width:260)
            HStack(spacing:0) {
                stat("ALTITUDE",num(24.6+sin(t*0.3)),"m")
                Divider()
                stat("VELOCITY",num(5.2+cos(t*0.5)),"m/s")
                Divider()
                stat("HEADING","\(Int(128+17*sin(t*0.2)))°","")
            }.frame(height:84).background(panel).clipShape(RoundedRectangle(cornerRadius:18))
            HStack {
                Text("System health").font(.headline)
                Spacer()
                mono("● NOMINAL",11,mint)
            }.padding(.top,4)
            VStack(spacing:0) {
                row("antenna.radiowaves.left.and.right","GPS","3D fix · 18 sats")
                Divider()
                row("scope","Estimator","EKF2 · Healthy")
                Divider()
                row("wifi","Link","\(Int(15+4*sin(t))) ms · 0% loss")
            }.padding(.horizontal,16).background(panel).clipShape(RoundedRectangle(cornerRadius:18))
        }
    }
    var clock:String {
        let v = Int(t)+142
        return "\(v/600)\(v/60%10):\(v%60/10)\(v%10)"
    }
    func stat(_ label:String,_ value:String,_ unit:String)->some View {
        VStack(spacing:7) {
            mono(label,11,dim)
            HStack(alignment:.lastTextBaseline,spacing:3) {
                mono(value,25)
                if !unit.isEmpty { mono(unit,12,ice) }
            }
        }.frame(maxWidth:.infinity)
    }
    func row(_ icon:String,_ title:String,_ value:String)->some View {
        HStack {
            Glyph(index:icon == "wifi" ? 6 : (icon == "scope" ? 5:4)).foregroundStyle(ice)
            Text(title).font(.system(size:15))
            Spacer()
            mono(value,13)
        }.frame(height:44)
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
            default:
                for r in [1.0,6,10,14] { arc(12,19,r,222,318) }
            }
        }.stroke(style:StrokeStyle(lineWidth:1.8,lineCap:.round)).frame(width:22,height:22)
    }
}
