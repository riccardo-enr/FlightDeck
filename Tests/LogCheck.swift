import Foundation

func checkLogs(_ folder: String) -> String {
    guard let log = try? FlightLog(path:folder+"/flight.ulg"), log.vehicles.count == 1 else { return "Open" }
    let stats = log.stats(from:log.start,to:log.end)
    // The fixture flies 10 cm from its reference throughout.
    guard abs(stats.rmse-10) < 0.01, abs(stats.peak-10) < 0.01 else { return "RMSE" }
    guard log.hasReference, log.available == [0,4,5,6,7] else { return "Signals" }
    let curve = log.curve(5,from:log.start,to:log.end,limit:40)
    guard curve.count > 4, curve.count <= 40, abs(curve.last!.value-28.65) < 0.01 else { return "Curve" }
    let readout = log.readout(at:log.end,seconds:5)
    guard let scene = readout.scene, abs(scene.yaw-90) < 0.01,
          scene.layers.count == 2, scene.layers[1][0].count > 10 else { return "Scene" }
    guard readout.status.first?.value == "Offboard", readout.status.first?.warn == false else { return "Readings" }
    guard let match = try? log.match(from:log.end-3,to:log.end,with:log), match.residual < 0.02,
          abs(match.b.rmse-10) < 0.01 else { return "Match" }
    do { _ = try log.match(from:log.end,to:log.end,with:log); return "Empty match" } catch {}

    guard let two = try? FlightLog(path:folder+"/mavlink.tlog"), two.vehicles == ["MAV 1","MAV 2"] else { return "tlog" }
    two.select(1)
    guard two.overview().count > 100 else { return "Overview" }
    guard two.vehicle == 1, !two.hasReference, !two.rebuildReference() else { return "Vehicle" }
    do { _ = try FlightLog(path:folder+"/make_tlog.py"); return "Opened a script" }
    catch { guard error.localizedDescription.hasSuffix(" make_tlog.py") else { return "Reason" } }
    return "PASS"
}
