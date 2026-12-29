import Foundation

// Right-handed world in metres: east, up, south. North is camera-forward at yaw zero.
struct Point3 {
    let x,y,z: Double
    init(_ x: Double,_ y: Double,_ z: Double) { self.x=x; self.y=y; self.z=z }
    static let zero = Point3(0,0,0)
}

struct Trail {
    private(set) var points = [Point3]()
    private var origin: (Double,Double)?
    private var lastTime: Double?

    mutating func record(_ point: Point3, at time: Double) {
        if let lastTime, time-lastTime < 0.1 { return }
        guard point.x.isFinite, point.y.isFinite, point.z.isFinite else { return }
        lastTime = time
        points.append(point)
        if points.count > 180 { points.removeFirst() }
    }

    mutating func global(latitude: Double, longitude: Double, altitude: Double, at time: Double) {
        guard abs(latitude) <= 90, abs(longitude) <= 180, altitude.isFinite else { return }
        let start = origin ?? (latitude,longitude)
        origin = start
        let metres = 6371000.0 * Double.pi / 180
        var delta = longitude-start.1
        if delta > 180 { delta -= 360 }
        if delta < -180 { delta += 360 }
        let east = delta*metres*cos(start.0 * Double.pi / 180)
        record(Point3(east,altitude,(start.0-latitude)*metres),at:time)
    }
}

struct FlightScene {
    var layers: [[[Point3]]]
    let drone: Point3
    let yaw, pitch, roll: Double
    var gates = [Point3]()
    var obstacles = [Point3]()
    var metresPerUnit = 1.0

    static func measured(_ trail: Trail, heading: Double, pitch: Double, roll: Double) -> FlightScene {
        let end = trail.points.last ?? .zero
        var radius = 4.0
        for p in trail.points {
            radius = max(radius,abs(p.x-end.x),abs(p.z-end.z),abs(p.y-end.y)*2)
        }
        let scale = radius/8
        let path = trail.points.map { Point3(($0.x-end.x)/scale,($0.y-end.y)/scale,($0.z-end.z)/scale) }
        return FlightScene(layers:[[path]],drone:.zero,yaw:heading,pitch:pitch,roll:roll,metresPerUnit:scale)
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
