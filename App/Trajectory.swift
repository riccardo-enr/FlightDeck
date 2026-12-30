import SwiftUI
import Foundation

let pathColors = [ice,Color.white,amber,violet]

struct FlightViewer: View {
    let scene: FlightScene
    var readout: Readout? = nil
    @State private var angle = -0.46
    @State private var top = false
    @State private var zoom = 1.0
    @State private var shown = [true,true,true,true]
    #if os(iOS)
    @State private var dragged = 0.0
    @State private var pinched = 1.0
    #endif
    private let names = ["Actual","Reference","Prediction","MPPI samples"]

    var body: some View {
        ZStack {
            canvas
            VStack {
                HStack(alignment:.top) {
                    legend
                    Spacer()
                    controls
                }
                Spacer()
                if let readout { Instruments(readout:readout) }
            }.padding(12)
        }.background(panel).clipShape(RoundedRectangle(cornerRadius:16)).buttonStyle(.plain)
    }

    @ViewBuilder private var canvas: some View {
        #if os(iOS)
        RealityFlight(scene:scene,angle:angle,top:top,zoom:zoom,shown:shown)
            .contentShape(Rectangle())
            .gesture(DragGesture(minimumDistance:3).onChanged { v in
                angle -= (Double(v.translation.width)-dragged)*0.01
                dragged = Double(v.translation.width)
            }.onEnded { _ in dragged = 0 })
            .simultaneousGesture(MagnifyGesture().onChanged { v in
                zoom = min(3,max(0.5,zoom*Double(v.magnification)/pinched))
                pinched = Double(v.magnification)
            }.onEnded { _ in pinched = 1 })
            .accessibilityLabel("3D view of the flight. Drag to turn, pinch to zoom.")
        #else
        ProjectedFlight(scene:scene,angle:angle,top:top,zoom:zoom,shown:shown).frame(width:320,height:320)
        #endif
    }

    private var legend: some View {
        VStack(alignment:.leading,spacing:0) {
            ForEach(0..<scene.layers.count,id: \.self) { i in
                Button { shown[i].toggle() } label:{
                    HStack(spacing:7) {
                        Capsule().fill(pathColors[i]).frame(width:14,height:3)
                        Text(names[i]).font(.system(size:13))
                    }.opacity(shown[i] ? 1:0.4).frame(height:28).contentShape(Rectangle())
                }.accessibilityLabel((shown[i] ? "Hide ":"Show ")+names[i])
            }
        }
    }

    private var controls: some View {
        VStack(alignment:.trailing,spacing:6) {
            HStack(spacing:4) {
                #if !os(iOS)
                control("↶") { angle -= Double.pi/6 }
                control("↷") { angle += Double.pi/6 }
                #endif
                control(top ? "Orbit":"Top") { top.toggle() }
                control("Reset") { angle = -0.46; top = false; zoom = 1 }
            }
            label(num(2*scene.metresPerUnit)+" m grid",11)
        }
    }

    private func control(_ text: String, _ action: @escaping () -> Void) -> some View {
        Button(action:action) {
            Text(text).font(.system(size:13)).foregroundStyle(dim)
                .padding(.horizontal,10).frame(height:32).background(raised.opacity(0.8))
                .clipShape(RoundedRectangle(cornerRadius:8))
        }
    }
}

#if !os(iOS)
struct ProjectedFlight: View {
    let scene: FlightScene
    let angle: Double
    let top: Bool
    let zoom: Double
    let shown: [Bool]

    func project(_ p: Point3) -> CGPoint {
        let tilt = top ? Double.pi/2 : 0.59
        let x = cos(angle)*p.x-sin(angle)*p.z
        let depth = sin(angle)*p.x+cos(angle)*p.z
        let z = depth*cos(tilt)+p.y*sin(tilt)
        let k = 415/max(3,36/zoom-z)
        return CGPoint(x:160+x*k,y:149+(depth*sin(tilt)-p.y*cos(tilt))*k)
    }

    func line(_ p: inout Path,_ a: Point3,_ b: Point3) {
        p.move(to:project(a))
        p.addLine(to:project(b))
    }

    var body: some View {
        ZStack {
            Path { p in
                for i in -6...6 {
                    let f = Double(i)*2
                    line(&p,Point3(f,-4,-12),Point3(f,-4,12))
                    line(&p,Point3(-12,-4,f),Point3(12,-4,f))
                }
            }.stroke(ice.opacity(0.16),lineWidth:1)
            ForEach(0..<scene.obstacles.count,id: \.self) { i in
                let o = scene.obstacles[i]
                Path { p in
                    for sign in [-1.0,1.0] {
                        for side in [-1.0,1.0] {
                            line(&p,Point3(o.x+sign,-4,side),Point3(o.x+sign,o.y,side))
                            let y = side == 1 ? -4.0:o.y
                            line(&p,Point3(o.x-1,y,sign),Point3(o.x+1,y,sign))
                            line(&p,Point3(o.x+sign,y,-1),Point3(o.x+sign,y,1))
                        }
                    }
                }.stroke(amber.opacity(0.8),lineWidth:1.4)
            }
            ForEach(0..<scene.layers.count,id: \.self) { j in
                let i = scene.layers.count-j-1
                if shown[i] {
                    Path { p in
                        for path in scene.layers[i] {
                            for (index,point) in path.enumerated() {
                                if index == 0 { p.move(to:project(point)) }
                                else { p.addLine(to:project(point)) }
                            }
                        }
                    }.stroke(pathColors[i].opacity(i == 3 ? 0.62:1),lineWidth:i == 0 ? 3.5 : (i == 2 ? 2.5:1))
                }
            }
            ForEach(0..<scene.gates.count,id: \.self) { i in
                let pt = project(scene.gates[i])
                Circle().fill(panel).frame(width:9,height:9).position(x:pt.x,y:pt.y)
                Circle().stroke(Color.white,lineWidth:2).frame(width:10,height:10).position(x:pt.x,y:pt.y)
            }
            let d = scene.drone
            let pos = project(d)
            Path { p in line(&p,d,Point3(d.x,-4,d.z)) }.stroke(ice.opacity(0.6),lineWidth:1)
            ZStack {
                ForEach(0..<4,id: \.self) { i in
                    ZStack {
                        Rectangle().fill(Color.white).frame(width:3,height:16).offset(y:-8)
                        Circle().fill(panel).frame(width:12,height:12).offset(y:-16)
                        Circle().stroke(i == 0 || i == 3 ? ice:Color.white,lineWidth:2).frame(width:12,height:12).offset(y:-16)
                    }.rotationEffect(.degrees(Double(i)*90+45))
                }
                RoundedRectangle(cornerRadius:4).fill(ice).frame(width:10,height:18)
                Circle().fill(.white).frame(width:5,height:5).offset(y:-6)
            }.rotationEffect(.degrees(scene.yaw+angle*180/Double.pi)).position(x:pos.x,y:pos.y)
        }
    }
}
#endif
