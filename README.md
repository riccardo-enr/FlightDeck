# FlightDeck

A read-only SwiftUI telemetry dashboard for robotics researchers.

Version 0.2 is in development. FlightDeck starts in simulation. The native iPhone app can subscribe to PX4 odometry on a local ROS 2 network. It sends no flight commands.

## Run on iPhone

Open FlightDeck.xcodeproj in Xcode 16 or newer. Select an iPhone simulator running iOS 17 or newer and press Run. For a physical device, choose a signing team first.

Tap SIM to pause all three views at the same instant.

- **Dashboard** shows attitude, flight metrics and system health.
- **Trajectory** overlays simulated flight paths, NMPC predictions and MPPI samples. Toggle layers or switch to the top view.
- **Control** plots a selected signal and shows tracking RMSE and peak error over ten seconds.

## Live odometry (0.2 preview)

1. On the Jetson, source your ROS 2 workspace with matching `px4_msgs` definitions. Check `ros2 topic info /fmu/out/vehicle_odometry` and confirm a publisher of type `px4_msgs/msg/VehicleOdometry`.
2. With the ROS 2 Foxglove Bridge installed, run `ros2 launch foxglove_bridge foxglove_bridge_launch.xml`. Keep port 8765 on a trusted lab network.
3. Join the same Wi-Fi on your iPhone. Tap the Wi-Fi icon beside FlightDeck, enter the bridge URL (for example `ws://192.168.1.42:8765`) and adjust the topic for any namespace or version suffix. Tap **Connect** and allow local network access. Use `wss://` for a TLS-enabled bridge.
4. Verify the readings against a stationary simulator before monitoring experiments. Stop the publisher to check that readings disappear after two seconds. Tap **Back to SIM** to disconnect and resume the simulator.

The live panel expects Foxglove WebSocket v1 and little-endian ROS 2 CDR with PX4's NED pose frame and scalar-first quaternion. Local altitude is negative NED z, heading is yaw in degrees, and speed is the 3D velocity magnitude. Unknown velocity is shown as a dash. Freshness measures valid packet arrival, so replayed data can also appear live. After 12 seconds without valid odometry, a socket failure or loss of the odometry topic, FlightDeck clears the panel and retries after 1, 2, 4 and 8 seconds. Valid odometry resets the retry count. Disconnect or leave the panel to cancel.

### Optional live telemetry

The client discovers these sibling topics under the same namespace as the selected odometry topic. It uses the first matching CDR channel with a supported ROS 2 message definition, including numbered topic suffixes such as `_v1`.

| Topic | PX4 message | Display |
| --- | --- | --- |
| `battery_status` | `BatteryStatus` | Remaining charge, highlighted at or below 20% |
| `vehicle_gnss` or `vehicle_gps_position` | `VehicleGnss` with nested `SensorGnss`, or legacy `SensorGps` | Fix type and satellites used |
| `estimator_status_flags` | `EstimatorStatusFlags` | Tilt and yaw alignment only |

A dash indicates missing or unsupported data. Each optional reading becomes stale independently after five seconds. EKF alignment alone cannot establish estimator health. Bridge RTT measures WebSocket ping time every three seconds, including the return trip. It does not measure sensor latency or packet loss.

Trajectory and control plots remain simulation-only. Browser previews cannot connect to the bridge. Native iOS and Jetson integration still need device testing.

Run the decoder checks with a Swift toolchain from the repository root.

```sh
swiftc App/Odometry.swift App/Health.swift Tests/DecoderCheck.swift Tests/HealthCheck.swift Tests/main.swift -o /tmp/flightdeck-check
/tmp/flightdeck-check
```

## iPhone roadmap

Additional live topics, RealityKit visualization, custom topic selection, MCAP playback and Apple Watch alerts.

## FlightDeck Linux (planned)

FlightDeck Linux is a proposed Ubuntu desktop app for monitoring ROS 2 flights and comparing controller performance across experiments. The current release includes only the iPhone app.

The desktop app would subscribe directly to ROS 2 telemetry from PX4 or Gazebo and the onboard controllers. Monitoring would be read-only, with flight control remaining on the Jetson. The proposed interface uses Qt 6 and QML, with Qt Quick 3D for the flight scene.

### Research workflow

- **Monitor a flight.** Overlay the measured and reference paths, NMPC predictions and MPPI samples alongside obstacles and waypoints. Switch between vehicles in a multi-drone experiment.
- **Investigate tracking errors.** Select a moment on the trajectory to inspect thrust, body rates, HOSM disturbance estimates, solver time and controller frequency on a shared timeline.
- **Compare experiments.** Record and replay MCAP files, compare tracking RMSE and peak error over matching flight segments, and export measurements to CSV or MATLAB.

For example, after a drone overshoots a waypoint, a researcher could replay the turn and check whether the error coincided with a solver delay or a change in estimated external force.
