func checkStudio() -> String {
    let fields = NumericField.parse("uint8 FLAG=1\nint8 flag\nfloat32[2] force\nint16 count\nstring text\nfloat32 unreachable")
    var bytes = [UInt8](repeating:0,count:31)
    bytes[0] = 1
    bytes[14] = 1
    bytes[17] = 255
    bytes[23] = 128
    bytes[24] = 63
    bytes[29] = 254
    bytes[30] = 255
    guard fields.count == 4, fields[0].decode(bytes) == -1, fields[1].decode(bytes) == 1,
          fields[2].name == "force[1]", fields[3].decode(bytes) == -2,
          fields[3].decode(Array(bytes.prefix(30))) == nil else { return "CDR" }
    var log = SignalLog()
    for i in 0...5000 { log.record("x",Double(i),at:Double(i)/10) }
    log.record("x",.nan,at:501)
    guard log.window("x",end:500,seconds:10).count == 101,
          (log.streams["x"]?.count ?? 0) <= 351, abs((log.frequency("x") ?? 0)-10) < 0.01 else { return "Window" }
    for i in DemoSignals.names.indices where !DemoSignals.value(i,1).isFinite { return "Demo" }
    log.recordPose(.init(time:501,location:.zero,heading:45,pitch:10,roll:0))
    log.recordPose(.init(time:502,location:Point3(1,2,3),heading:90,pitch:0,roll:0))
    guard log.scene(at:501.5)?.yaw == 45, log.scene(at:505) == nil,
          log.scene(at:500) == nil else { return "Cursor" }
    guard NumericField.parse("float32[<=20] list\nfloat32 wrong").isEmpty else { return "Variable array" }
    var pick = WorkspaceSelection(names:["a","b","c","d"])
    pick.toggle("e")
    pick.toggle("c")
    guard pick.names == ["a","b","d"] else { return "Selection" }
    return "PASS"
}
