import SwiftUI
import Foundation

let pathColors = [ice,Color.white,amber,Color(red:0.72,green:0.49,blue:1)]
struct Track: View {
    let t: Double
    var body: some View { FlightViewer(scene:FlightScene.simulation(t),live:false) }
}

struct FlightViewer: View {
    let scene: FlightScene
    let live: Bool
    @State private var angle = -0.46
    @State private var top = false
    @State private var zoom = 1.0
    @State private var shown = [true,true,true,true]
    private let names = ["Actual","Reference","NMPC prediction","MPPI samples"]
    var body: some View {
        VStack(spacing:12) {
            HStack {
                Text(live ? "Position trail" : "Trajectory").font(.title2.bold())
                Spacer()
                mono(live ? "MEASURED" : "SIM  /  3D",12,ice)
            }
            ZStack {
                #if os(iOS)
                RealityFlight(scene:scene,angle:angle,top:top,zoom:zoom,shown:shown)
                #else
                ProjectedFlight(scene:scene,angle:angle,top:top,zoom:zoom,shown:shown)
                #endif
                VStack {
                    HStack {
                        mono(top ? "TOP" : "ORBIT",11,dim)
                        Spacer()
                        mono(num(2*scene.metresPerUnit)+" m / grid",11,dim)
                    }
                    Spacer()
                    HStack {
                        mono(live ? "CENTRED ON VEHICLE" : "4 WAYPOINTS",10,dim)
                        Spacer()
                        if !live { mono("2 OBSTACLES",10,amber) }
                    }
                }.padding(13).allowsHitTesting(false)
            }.frame(width:320,height:320).background(panel).clipShape(RoundedRectangle(cornerRadius:20))
            HStack(spacing:6) {
                control("↶") { angle -= Double.pi/6 }
                control(top ? "Orbit":"Top") { top.toggle() }
                control("↷") { angle += Double.pi/6 }
                control("−") { zoom = max(0.7,zoom-0.2) }
                control("+") { zoom = min(2,zoom+0.2) }
                control("Reset") { angle = -0.46; top = false; zoom = 1 }
            }
            if !live {
                ForEach(0..<4,id: \.self) { i in
                    Button { shown[i].toggle() } label:{
                        HStack(spacing:12) {
                            Capsule().fill(pathColors[i]).frame(width:20,height:3)
                            Text(names[i]).font(.system(size:16,weight:.medium))
                            Spacer()
                            mono(shown[i] ? "ON":"OFF",12,shown[i] ? ice:dim)
                        }.padding(.horizontal,16).frame(height:48).background(panel).clipShape(RoundedRectangle(cornerRadius:14))
                    }
                }
            }
        }.buttonStyle(.plain)
    }

    func control(_ label: String, _ action: @escaping () -> Void) -> some View {
        Button(action:action) {
            Text(label).font(.system(size:label.count == 1 ? 21:14,weight:.semibold))
                .foregroundStyle(ice).frame(maxWidth:.infinity).frame(height:44)
                .background(ice.opacity(0.1)).clipShape(RoundedRectangle(cornerRadius:12))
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
