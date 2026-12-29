func checkHealth() -> String {
    var b = [UInt8](repeating:0,count:64)
    b[0] = 1
    b[14] = 1
    b[25] = 1
    b[32] = 63
    let schema = "uint64 timestamp\nbool connected # comment\nuint8 TEST=2\nfloat32 remaining"
    guard let battery = HealthLayout(.battery,schema:"BatteryStatus",definition:schema),
          let reading = battery.decode(b,at:1), reading.value == "50%",
          reading.display(at:7) == "Stale", reading.display(at:2) == "50%" else { return "battery" }
    b[32] = 255
    guard battery.decode(b,at:0) == nil,
          battery.decode(Array(b.prefix(28)),at:0) == nil,
          HealthLayout(.battery,schema:"BatteryStatus",definition:"string unsupported\n"+schema) == nil
          else { return "invalid input" }
    let receiver = "uint8 fix_type\nfloat32[3] vector\nuint8 satellites_used"
    let wrapper = "uint64 timestamp\npx4_msgs/SensorGnss receiver\nuint8 ignored\n====\nMSG: px4_msgs/msg/SensorGnss\n"
    b[25] = 6
    b[41] = 15
    guard Instrument.gps.accepts("/fmu/out/vehicle_gnss_v1","VehicleGnss"),
          HealthLayout(.gps,schema:"VehicleGnss",definition:wrapper+receiver)?.decode(b,at:2)?.value == "RTK fixed · 15 sats",
          HealthLayout(.gps,schema:"SensorGps",definition:"uint64 timestamp\n"+receiver)?.decode(b,at:2)?.value == "RTK fixed · 15 sats"
          else { return "GNSS" }
    b[17] = 1
    let flags = "bool cs_tilt_align\nbool cs_yaw_align"
    guard let layout = HealthLayout(.alignment,schema:"EstimatorStatusFlags",definition:flags),
          layout.decode(b,at:1)?.warning == true else { return "tilt" }
    b[18] = 1
    guard layout.decode(b,at:1)?.warning == false else { return "yaw" }
    return "PASS"
}
