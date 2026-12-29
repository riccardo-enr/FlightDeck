# FlightDeck

Read-only flight telemetry for robotics researchers. FlightDeck never sends flight commands.

- **[FlightDeck Linux](#flightdeck-linux)** is a desktop app for live ROS 2 and MAVLink telemetry, replay and controller comparison.
- **[FlightDeck for iPhone](#run-on-iphone)** is a SwiftUI dashboard that runs on simulated data.

![FlightDeck Linux showing a simulated flight with its reference, prediction and MPPI samples](docs/linux-flight.png)

## FlightDeck Linux

- **Monitor a flight.** See the measured and reference paths, predictions, MPPI samples, obstacles and waypoints in 3D. Switch between vehicles in a multi-drone experiment.
- **Investigate tracking errors.** Click a moment on the trajectory to see thrust, body rates, HOSM force estimates, solver time and controller frequency at that instant, on one shared timeline.
- **Compare experiments.** Record and replay flights, compare RMSE and peak error over matching segments, and export to CSV or MATLAB.

For example, after a drone overshoots a waypoint, press **Go to peak** and check whether a solver delay or a change in estimated force came first.

![Comparison of two simulated runs over the same reference](docs/linux-compare.png)

Both screenshots show the built-in simulation.

### Install

On Ubuntu 24.04:

```sh
sudo apt install build-essential cmake qt6-base-dev qt6-declarative-dev qt6-quick3d-dev libqt6svg6 \
  qml6-module-qtquick qml6-module-qtquick-controls qml6-module-qtquick-dialogs \
  qml6-module-qtquick-layouts qml6-module-qtquick-templates qml6-module-qtquick-window \
  qml6-module-qtqml-workerscript qml6-module-qt-labs-folderlistmodel \
  qml6-module-quick3d qml6-module-quick3d-helpers
```

**With ROS 2 Jazzy**, for ROS 2, MCAP and MAVLink. Build [px4_msgs](https://github.com/PX4/px4_msgs) from the branch that matches your PX4 firmware first.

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
| `flightdeck run1.mcap run2.tlog` | Recordings. A rosbag2 directory also works |

- In the 3D view, drag to orbit, right-drag to pan and scroll to zoom.
- In a plot, click to move the cursor or drag to select a segment. RMSE, export and comparison use that segment.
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

### How measurements are made

- Tracking error is the 3D distance between position and reference at each position sample. The reference is interpolated.
- ROS 2 times are when FlightDeck received each message, so link delay is included.
- Controller frequency is the rate of received commands over the last second.
- Comparison looks for the earliest place where run B follows the reference flown in run A's segment. If the references differ by more than 25 cm on average, it reports no match.

### Test

```sh
colcon test --base-paths linux && colcon test-result --verbose    # or: ctest --test-dir build
```

## Run on iPhone

Version 0.1 runs entirely on simulated data and has no connection to a vehicle.

Open FlightDeck.xcodeproj in Xcode 16 or newer. Select an iPhone simulator running iOS 17 or newer and press Run. For a physical device, choose a signing team first.

Tap SIM to pause all three views at the same instant.

- **Dashboard** shows attitude, flight metrics and system health.
- **Trajectory** overlays simulated flight paths, NMPC predictions and MPPI samples. Toggle layers or switch to the top view.
- **Control** plots a selected signal and shows tracking RMSE and peak error over ten seconds.

## iPhone roadmap

Read-only ROS 2 telemetry through Foxglove Bridge, RealityKit visualization, custom topic selection, MCAP playback and Apple Watch alerts.
