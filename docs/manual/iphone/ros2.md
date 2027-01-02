# ROS 2 live odometry

1. On the Jetson, source your ROS 2 workspace with matching `px4_msgs`
   definitions. Check `ros2 topic info /fmu/out/vehicle_odometry` and confirm a
   publisher of type `px4_msgs/msg/VehicleOdometry`.
2. With the ROS 2 Foxglove Bridge installed, run
   `ros2 launch foxglove_bridge foxglove_bridge_launch.xml`. Keep port 8765 on a
   trusted lab network.
3. Join the same Wi-Fi on your iPhone. In FlightDeck, tap the source name and
   then **ROS 2**. Enter the bridge URL (for example `ws://192.168.1.42:8765`)
   and adjust the topic for any namespace or version suffix. Tap **Connect** and
   allow local network access. Use `wss://` for a TLS-enabled bridge.
4. Verify the readings against a stationary simulator before monitoring
   experiments. Stop the publisher to check that readings disappear after two
   seconds. Tap **Disconnect** in Sources when you are done.

The live panel expects Foxglove WebSocket v1 and little-endian ROS 2 CDR with
PX4's NED pose frame and scalar-first quaternion. Local altitude is negative NED
z, heading is yaw in degrees, and speed is the 3D velocity magnitude. Unknown
velocity is shown as a dash. Freshness measures valid packet arrival, so
replayed data can also appear live. After 12 seconds without valid odometry and
no custom subscriptions, a socket failure or loss of the odometry topic,
FlightDeck clears the panel and retries after 1, 2, 4 and 8 seconds. Valid
odometry resets the retry count. Disconnect to cancel.

## Optional live telemetry

The client discovers these sibling topics under the same namespace as the
selected odometry topic. It uses the first matching CDR channel with a supported
ROS 2 message definition, including numbered topic suffixes such as `_v1`.

| Topic                                    | PX4 message                                                   | Display                                       |
| ---------------------------------------- | ------------------------------------------------------------- | --------------------------------------------- |
| `battery_status`                         | `BatteryStatus`                                               | Remaining charge, highlighted at or below 20% |
| `vehicle_gnss` or `vehicle_gps_position` | `VehicleGnss` with nested `SensorGnss`, or legacy `SensorGps` | Fix type and satellites used                  |
| `estimator_status_flags`                 | `EstimatorStatusFlags`                                        | Tilt and yaw alignment only                   |

A dash indicates missing or unsupported data. Each optional reading becomes
stale independently after five seconds. EKF alignment alone cannot establish
estimator health. Bridge RTT measures WebSocket ping time every three seconds,
including the return trip. It does not measure sensor latency or packet loss.

Built-in controller presets and predicted paths remain simulation-only. Browser
previews cannot connect to the bridge. Native iOS and Jetson integration still
need device testing.
