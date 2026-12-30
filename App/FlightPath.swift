import Foundation

// Right-handed world in metres: east, up, south. North is camera-forward at yaw zero.
struct Point3 {
    let x,y,z: Double
    init(_ x: Double,_ y: Double,_ z: Double) { self.x=x; self.y=y; self.z=z }
    init(north: Double, east: Double, down: Double) { self.init(east,-down,-north) }
    static let zero = Point3(0,0,0)
}

struct Trail {
    private(set) var points = [Point3]()
    private var lastTime: Double?

    mutating func record(_ point: Point3, at time: Double) {
        if let lastTime, time-lastTime < 0.1 { return }
        guard point.x.isFinite, point.y.isFinite, point.z.isFinite else { return }
        lastTime = time
        points.append(point)
        if points.count > 180 { points.removeFirst() }
    }
}

// What the Flight screen shows, whatever the source.
struct Readout {
    struct Status {
        let name, value: String
        var warn = false
    }
    var status = [Status]()
    var altitude, speed, heading, roll, pitch: Double?
    var scene: FlightScene?
}

struct FlightScene {
    var layers: [[[Point3]]]
    let drone: Point3
    let yaw, pitch, roll: Double
    var gates = [Point3]()
    var obstacles = [Point3]()
    var metresPerUnit = 1.0

    static func measured(_ trail: Trail, heading: Double, pitch: Double, roll: Double) -> FlightScene {
        measured(trail.points,reference:[],heading:heading,pitch:pitch,roll:roll)
    }

    // Centred on the last point and scaled to fit.
    static func measured(_ points: [Point3], reference: [Point3], heading: Double, pitch: Double, roll: Double) -> FlightScene {
        let end = points.last ?? .zero
        var radius = 4.0
        for p in points {
            radius = max(radius,abs(p.x-end.x),abs(p.z-end.z),abs(p.y-end.y)*2)
        }
        let scale = radius/8
        func fit(_ p: Point3) -> Point3 { Point3((p.x-end.x)/scale,(p.y-end.y)/scale,(p.z-end.z)/scale) }
        var layers = [[points.map(fit)]]
        if !reference.isEmpty { layers.append([reference.map(fit)]) }
        return FlightScene(layers:layers,drone:.zero,yaw:heading,pitch:pitch,roll:roll,metresPerUnit:scale)
    }

    static func simulatedPoint(_ s: Double, actual: Bool) -> Point3 {
        let a = s*0.32
        let error = actual ? errorCM(s)/100 : 0
        return Point3(8.7*sin(a)+error*cos(s),1.8*cos(2*a)+0.7*sin(a)+error*sin(s),5.8*sin(2*a))
    }

    static func simulation(_ t: Double) -> FlightScene {
        func reference(_ s: Double) -> Point3 { simulatedPoint(s,actual:false) }
        func actual(_ s: Double) -> Point3 { simulatedPoint(s,actual:true) }
        let current = actual(t)
        let past = (0...96).map { actual(t-12+Double($0)/8) }
        let route = (0...120).map { reference(Double($0)*Double.pi/19.2) }
        func forecast(_ index: Int) -> [Point3] {
            (0...24).map { i in
                let u = Double(i)/24
                let p = reference(t+4*u)
                let offset = Double(index)*u*0.29
                let start = reference(t)
                return Point3(p.x+(current.x-start.x)*(1-u)+offset*cos(t),
                              p.y+(current.y-start.y)*(1-u)+offset*sin(Double(index)),
                              p.z+offset*sin(t))
            }
        }
        let samples = (-7...7).filter { $0 != 0 }.map(forecast)
        let gates = [15,45,75,105].map { route[$0] }
        let target = reference(t+0.05)
        let start = reference(t)
        let yaw = atan2(target.x-start.x,start.z-target.z)*180/Double.pi
        return FlightScene(layers:[[past],[route],[forecast(0)],samples],drone:current,
                           yaw:yaw,pitch:4+3*sin(t*0.65),roll:12+7*sin(t*0.42),
                           gates:gates,obstacles:[Point3(-6,-1,0),Point3(6,0,0)])
    }
}
func errorCM(_ t:Double)->Double { 8+3*sin(t*2)+2*cos(t*4.6)+sin(t*7) }
