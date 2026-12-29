func checkTrail() -> String {
    var trail = Trail()
    trail.global(latitude:0,longitude:179.99999,altitude:5,at:0)
    trail.global(latitude:0.00001,longitude:-179.99999,altitude:7,at:1)
    guard let last = trail.points.last, abs(last.x-2.224) < 0.01,
          abs(last.z+1.112) < 0.01, last.y == 7 else { return "Axes" }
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
