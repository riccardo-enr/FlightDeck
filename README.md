# FlightDeck

Read-only flight telemetry for robotics researchers. FlightDeck never sends flight commands.

- **[FlightDeck Linux](#flightdeck-linux)** is a desktop app for live ROS 2 and MAVLink telemetry, replay and controller comparison.
- **[FlightDeck for iPhone](#flightdeck-for-iphone)** is a SwiftUI dashboard with a simulator and live MAVLink or Foxglove Bridge telemetry.

![FlightDeck Linux showing a simulated flight with its reference, prediction and MPPI samples](docs/linux-flight.png)

## FlightDeck Linux

- **Monitor a flight.** See the measured and reference paths, predictions, MPPI samples, obstacles and waypoints in 3D. Switch between vehicles in a multi-drone experiment.
- **Investigate tracking errors.** Click a moment on the trajectory to see thrust, body rates, HOSM force estimates, solver time and controller frequency at that instant, on one shared timeline.
- **Compare experiments.** Record and replay flights, compare RMSE and peak error over matching segments, and export to CSV.

For example, after a drone overshoots a waypoint, press **Go to peak** and check whether a solver delay or a change in estimated force came first.

![Comparison of two simulated runs over the same reference](docs/linux-compare.png)

Both screenshots show the built-in simulation.

### Install

On Ubuntu 24.04:

```sh
sudo apt install build-essential cmake qt6-base-dev qt6-declarative-dev qt6-quick3d-dev \
  qt6-shadertools-dev libqt6svg6 \
  qml6-module-qtquick qml6-module-qtquick-controls qml6-module-qtquick-dialogs \
  qml6-module-qtquick-layouts qml6-module-qtquick-templates qml6-module-qtquick-window \
  qml6-module-qtqml-workerscript qml6-module-qt-labs-folderlistmodel \
  qml6-module-quick3d qml6-module-quick3d-helpers
```

**With ROS 2 Jazzy**, for ROS 2, MCAP and MAVLink. Build [px4_msgs](https://github.com/PX4/px4_msgs) from the branch that matches your PX4 firmware first. PX4 1.17 and 1.18 are supported.

```sh
sudo apt install ros-jazzy-rosbag2-storage-mcap
source /opt/ros/jazzy/setup.bash
source ~/px4_ws/install/setup.bash    # your px4_msgs workspace
colcon build --base-paths linux
source install/setup.bash
ros2 run flightdeck_linux flightdeck
```

**Without ROS 2**, for MAVLink only:

```sh
cmake -S linux -B build -DFLIGHTDECK_ROS=OFF
cmake --build build -j
./build/flightdeck
```

### Use

| Command | Shows |
| --- | --- |
| `flightdeck` | Live ROS 2, or MAVLink on UDP port 14550 in a build without ROS 2 |
| `flightdeck --mavlink 14540` | Live MAVLink on another UDP port |
| `flightdeck --demo` | A simulated flight, with a second run to compare |
| `flightdeck run1.mcap log.ulg run2.tlog` | Recordings and PX4 logs. A rosbag2 directory also works |

- In the 3D view, drag to orbit, right-drag to pan and scroll to zoom.
- In a plot, click to move the cursor or drag to select a segment. RMSE, export and comparison use that segment.
- **Moments** in the sidebar lists error peaks, slow solves, mode changes and gaps in position data. Click one to jump there, or press N and P for the next and previous.
- The strip at the bottom shows the whole flight's tracking error, or its altitude if there is no reference. Click it to move through the flight.
- Drag across a plot to measure only that part, and press Escape to clear it. Point at a plot to read its values there.
- Space pauses and resumes. The arrow keys step by 0.1 s. Pausing a live flight does not interrupt a recording.
- **Record** saves to `~/flightdeck/recordings`: ROS 2 as an MCAP rosbag2 directory, MAVLink as a `.tlog`.
- A live flight keeps its last ten minutes in memory. Recordings have no limit.

To try the ROS 2 path without PX4, run `ros2 run flightdeck_linux demo_publisher --ros-args -p vehicles:=2`.

### ROS 2 topics

FlightDeck finds topics as they appear. Each one may sit under a vehicle namespace such as `/px4_1`, and PX4 version suffixes such as `_v4` are handled.

| Shows | Default topic | Type |
| --- | --- | --- |
| Pose, body rates | `/fmu/out/vehicle_odometry` | `px4_msgs/VehicleOdometry` |
| Thrust, rate setpoints, controller frequency | `/fmu/in/vehicle_rates_setpoint` | `px4_msgs/VehicleRatesSetpoint` |
| Controller frequency, for acceleration control | `/fmu/in/trajectory_setpoint` | `px4_msgs/TrajectorySetpoint` |
| Health | `/fmu/out/vehicle_status`, `battery_status`, `vehicle_gps_position`, `estimator_status_flags`, `timesync_status` | `px4_msgs` |
| Reference | `/position_controller/reference` | `px4_msgs/TrajectorySetpoint` |
| Reference preview | `/position_controller/trajectory` | `nav_msgs/Path` |
| HOSM force, NED | `/wrench_observer/external_force` | `geometry_msgs/Vector3Stamped` |
| **Prediction** | `/position_controller/prediction` | `nav_msgs/Path` |
| **MPPI samples** | `/position_controller/samples` | `visualization_msgs/MarkerArray` of `LINE_STRIP` |
| **Solver time**, ms | `/position_controller/solve_time_ms` | `std_msgs/Float64` |
| **Obstacles** | `/obstacles` | `visualization_msgs/MarkerArray` of cubes, spheres and cylinders |
| **Waypoints** | `/waypoints` | `nav_msgs/Path` |

The other defaults match PX4 and [uavlib-ros2](https://github.com/riccardo-enr/uavlib-ros2). uavlib-ros2 does not publish the topics in bold yet, so those views stay empty until a node does.

Paths and markers with an empty `frame_id`, or one containing `ned`, are read as NED. Any other frame is read as ENU.

To rename topics, or to place vehicles that each start at their own origin, pass `--config` with a file like [`linux/config/example.json`](linux/config/example.json). Offsets are north, east and down in metres.

### MAVLink

FlightDeck reads attitude, local position, position and attitude targets, battery, GPS, estimator status and flight mode, over UDP. For a serial or TCP link, forward it with [mavlink-router](https://github.com/mavlink-router/mavlink-router).

- FlightDeck sends nothing, not even a heartbeat, so it cannot request streams. The autopilot must already be sending to its port.
- Only one program can normally listen on a port. Use a different one if QGroundControl has 14550.
- PX4 streams position slowly on its ground-station link. Use an onboard link, usually port 14540, for tracking analysis.
- Predictions, samples, solver time, HOSM force and controller frequency need ROS 2.

### PX4 logs

Open a `.ulg` to replay a flight or compare it with any other recording. No ROS 2 is needed.

PX4 only logs position setpoints that it receives. The uavlib-ros2 rate controllers keep their reference in ROS, so their logs have no tracking error by default. If the flight was the uavlib-ros2 figure-eight, FlightDeck can rebuild the reference:

```sh
flightdeck --config linux/config/uavlib-lemniscate.json mppi.ulg nmpc.ulg
```

As in uavlib-ros2's `compare_flights.py`, the figure starts when the vehicle climbs through 1.8 m in offboard mode. The rebuilt start time depends on how often PX4 logged position, so prefer a ROS 2 recording for fine comparisons. Edit the file if you flew a different size or speed.

Logs do not contain predictions, MPPI samples, solver time or HOSM force. Controller frequency is not shown, because PX4 logs only some of the setpoints.

### How measurements are made

- Tracking error is the 3D distance between position and reference at each position sample. The reference is interpolated.
- In exported CSV files, `timestamp_s` is Unix time, or the autopilot's own clock for `.ulg` logs.
- ROS 2 times are when FlightDeck received each message, so link delay is included.
- Controller frequency is the rate of received commands over the last second.
- Comparison looks for the earliest place where run B follows the reference flown in run A's segment. If the references differ by more than 25 cm on average, it reports no match.

### Test

```sh
colcon test --base-paths linux && colcon test-result --verbose    # or: ctest --test-dir build
```

## FlightDeck for iPhone

Version 0.4 is in development. FlightDeck starts in simulation. The native iPhone app can receive telemetry over MAVLink UDP or ROS 2 Foxglove Bridge. It sends no flight commands.

### Run on iPhone

Open FlightDeck.xcodeproj in Xcode 16 or newer. Select an iPhone simulator running iOS 17 or newer and press Run. For a physical device, choose a signing team first.

Tap SIM to pause all three views at the same instant.

- **Dashboard** shows attitude, flight metrics and system health.
- **Trajectory** overlays simulated flight paths, NMPC predictions and MPPI samples. Toggle layers or switch to the top view.
- **Studio** plots up to four signals with a shared time cursor.

### Telemetry Studio (0.4 preview)

Select **Studio** to explore 22 simulated signals. Start with Flight, NMPC, MPPI or HOSM, then tap **Signals +** to change the selection. Remove a trace before adding a fifth. Tracking RMS and maximum use the full selected window. The MPPI cost, effective sample count and solver diagnostics are illustrative.

Choose a 5, 10 or 30 second window. Drag across the chart to pause and inspect a sample, or step by 0.1 seconds with the arrows. **End** moves to the newest sample. Tap **PAUSED** to resume simulation. The aircraft below the chart and the Trajectory tab follow the same simulated cursor.

On iPhone, open the Wi-Fi sheet and start a connection. Scroll to Telemetry Studio in the active source. Filter fields by name, select traces and optionally enter unit labels. Traces with the same unit share a vertical range. Unlabelled traces scale independently. Unit labels do not convert values. Pinch to change the window. Save a named layout per source with SwiftData. Saving the same name replaces that layout.

- **ROS 2** lists numeric fields advertised over Foxglove in little-endian ROS 2 CDR. Select fields to subscribe. Discovery covers primitive scalars and fixed arrays up to the first variable-length or compound field, with up to 256 fields per channel and messages under 64 KiB. Choose the controller's actual published fields for live plots.
- **MAVLink** lists decoded signals as supported messages arrive, including attitude, ground speed, altitude, battery, arming state and GPS. It does not request additional streams.
- **Freeze** takes a local snapshot while reception continues. Scrub to see the last values and measured pose at or before that time. A dash means no sample within two seconds. Timestamps and Hz use local arrival time. Each trace holds up to 4,096 samples, so fast feeds may cover less than 30 seconds. A valid position and attitude are needed to see the frozen trajectory.

The browser runs the simulation in WebAssembly and keeps one temporary layout while Studio is open. Live feeds, native charts, persistent layouts and RealityKit still need iPhone validation.

### 3D trajectories (0.3 preview)

Select **Trajectory** for a simulated figure-eight flight with four waypoints and two orange obstacles. The cyan line shows the past 12 seconds. White marks the reference, orange shows a four-second NMPC prediction and violet shows 14 MPPI samples. These illustrative curves come from the simulator. No optimizer runs on the phone.

Use the curved arrows to rotate in 30° increments. **Top** looks down along the vertical axis. **Orbit** restores the angled view. Use **+** and **−** to zoom. **Reset** restores the camera without changing layer visibility. Tap **SIM** to pause while comparing curves.

On iPhone, the Wi-Fi panel shows a separate **Position trail** with valid live position and attitude. The camera follows the vehicle and fits up to 180 recent samples, recorded at most ten times per second. The grid scale updates with the trail. The grid is a visual reference, not terrain. Losing position or disconnecting clears the trail. There are no simulated obstacles or predictions in a live session.

- ROS 2 uses VehicleOdometry north, east and down in metres.
- MAVLink uses LOCAL_POSITION_NED or ODOMETRY. Without them it uses GLOBAL_POSITION_INT, with altitude above home and a local tangent approximation from the first latitude and longitude. Use that for small flight areas.
- Both sources render east, up and south on the scene's X, Y and Z axes. The quadcopter is enlarged for visibility.

The native scene uses RealityKit in non-AR mode. The browser preview projects the same simulation geometry with SwiftUI. Native rendering and live flight integration still require device verification.

### MAVLink over UDP

1. Join a trusted Wi-Fi network and find the iPhone's IPv4 address under Settings → Wi-Fi → network details.
2. On the iPhone, tap the Wi-Fi icon in FlightDeck, select **MAVLink**, enter the local UDP port (default 14550) and vehicle system ID (default 1), then tap **Start listening**. Allow local network access.
3. Configure an existing autopilot stream or MAVLink router to forward unicast telemetry to the phone's IP and port. For example, add `--out=udp:192.168.1.42:14550` to a MAVProxy launch, replacing the address with your phone's. Keep existing outputs for other ground stations.
4. Check the readings with a simulator first. Switching sources, closing the sheet or tapping **Stop listening** closes the listener.

FlightDeck accepts unsigned MAVLink 1 and 2 common messages from autopilot component 1. Each UDP datagram must contain complete frames. The listener sends no heartbeat, rate requests or flight commands. Configure the sender to stream the required messages without waiting for a client. Use unique system IDs on a trusted network. CRC checks detect transmission errors but do not authenticate senders. Signed frames are discarded.

| Message | Instruments |
| --- | --- |
| HEARTBEAT | Arming state and PX4 mode, numeric custom mode for other autopilots |
| ATTITUDE, ATTITUDE_QUATERNION or ODOMETRY | Roll, pitch and yaw heading |
| LOCAL_POSITION_NED, ODOMETRY or GLOBAL_POSITION_INT | Altitude and horizontal ground speed |
| SYS_STATUS | Battery remaining |
| GPS_RAW_INT | Fix type and visible satellites |

Attitude and position expire after two seconds. Other messages expire after five seconds. The browser shows a fixed sample. Device reception still needs validation.

### Flight logs

Tap the Wi-Fi icon, select **Logs** and open PX4 `.ulg` or MAVLink `.tlog` files from the Files app.

- Move through the flight with the slider, or tap a moment such as an error peak or mode change.
- RMSE and peak error cover the 5, 10 or 30 seconds shown.
- If a log has no reference, **Rebuild the uavlib-ros2 figure-eight** adds the default one. See [PX4 logs](#px4-logs) for its limits.
- With two logs open, **Compare** finds where the other flight follows the reference shown.

Logs stay open until you close them or quit the app. This screen still needs iPhone validation.

### ROS 2 live odometry

1. On the Jetson, source your ROS 2 workspace with matching `px4_msgs` definitions. Check `ros2 topic info /fmu/out/vehicle_odometry` and confirm a publisher of type `px4_msgs/msg/VehicleOdometry`.
2. With the ROS 2 Foxglove Bridge installed, run `ros2 launch foxglove_bridge foxglove_bridge_launch.xml`. Keep port 8765 on a trusted lab network.
3. Join the same Wi-Fi on your iPhone. Tap the Wi-Fi icon beside FlightDeck, enter the bridge URL (for example `ws://192.168.1.42:8765`) and adjust the topic for any namespace or version suffix. Tap **Connect** and allow local network access. Use `wss://` for a TLS-enabled bridge.
4. Verify the readings against a stationary simulator before monitoring experiments. Stop the publisher to check that readings disappear after two seconds. Tap **Back to SIM** to disconnect and resume the simulator.

The live panel expects Foxglove WebSocket v1 and little-endian ROS 2 CDR with PX4's NED pose frame and scalar-first quaternion. Local altitude is negative NED z, heading is yaw in degrees, and speed is the 3D velocity magnitude. Unknown velocity is shown as a dash. Freshness measures valid packet arrival, so replayed data can also appear live. After 12 seconds without valid odometry and no custom subscriptions, a socket failure or loss of the odometry topic, FlightDeck clears the panel and retries after 1, 2, 4 and 8 seconds. Valid odometry resets the retry count. Disconnect or leave the panel to cancel.

#### Optional live telemetry

The client discovers these sibling topics under the same namespace as the selected odometry topic. It uses the first matching CDR channel with a supported ROS 2 message definition, including numbered topic suffixes such as `_v1`.

| Topic | PX4 message | Display |
| --- | --- | --- |
| `battery_status` | `BatteryStatus` | Remaining charge, highlighted at or below 20% |
| `vehicle_gnss` or `vehicle_gps_position` | `VehicleGnss` with nested `SensorGnss`, or legacy `SensorGps` | Fix type and satellites used |
| `estimator_status_flags` | `EstimatorStatusFlags` | Tilt and yaw alignment only |

A dash indicates missing or unsupported data. Each optional reading becomes stale independently after five seconds. EKF alignment alone cannot establish estimator health. Bridge RTT measures WebSocket ping time every three seconds, including the return trip. It does not measure sensor latency or packet loss.

Built-in controller presets and predicted paths remain simulation-only. Browser previews cannot connect to the bridge. Native iOS and Jetson integration still need device testing.

Run the decoder checks with a Swift toolchain on macOS or Linux.

```sh
Tests/run.sh
```

## Shared core

`core` is C++ without Qt, ROS or networking. Both apps use it to decode MAVLink, read `.ulg` and `.tlog` files, measure tracking error, find moments and match runs, so they report the same numbers.

- The Linux app includes the C++ headers.
- The iPhone app calls the C functions in `core/flightdeck.h`. Xcode compiles `core` as part of the app.
- ROS 2 decoding is separate. Linux uses the ROS 2 libraries, and the iPhone reads Foxglove messages in Swift.
- The browser preview has no C++, so it shows a fixed MAVLink sample and cannot open logs.

### Roadmap

Live controller paths, MCAP playback and Apple Watch alerts.
