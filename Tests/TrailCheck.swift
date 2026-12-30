func checkTrail() -> String {
    var trail = Trail()
    trail.record(Point3(north:0,east:0,down:-5),at:0)
    trail.record(Point3(north:1,east:2,down:-7),at:1)
    guard let last = trail.points.last, last.x == 2, last.z == -1, last.y == 7 else { return "Axes" }
    for i in 2...205 { trail.record(Point3(0,0,Double(i)),at:Double(i)) }
    guard trail.points.count == 180 else { return "History" }
    let scene = FlightScene.measured(trail,heading:0,pitch:0,roll:0)
    guard scene.layers[0][0].last?.z == 0, scene.layers[0][0].first?.z == -8 else { return "Fit" }
    let demo = FlightScene.simulation(2)
    for layer in [2,3] {
        for path in demo.layers[layer] {
            guard let p = path.first, abs(p.x-demo.drone.x) < 0.001, abs(p.y-demo.drone.y) < 0.001 else { return "Forecast" }
        }
    }
    return "PASS"
}
