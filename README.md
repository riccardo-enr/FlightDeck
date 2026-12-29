# FlightDeck

A read-only SwiftUI telemetry dashboard for robotics researchers.

Version 0.1 runs entirely on simulated data. It sends no flight commands and has no connection to a vehicle.

## Run on iPhone

Open FlightDeck.xcodeproj in Xcode 16 or newer. Select an iPhone simulator running iOS 17 or newer and press Run. For a physical device, choose a signing team first.

Tap SIM to pause all three views at the same instant.

- **Dashboard** shows attitude, flight metrics and system health.
- **Trajectory** overlays simulated flight paths, NMPC predictions and MPPI samples. Toggle layers or switch to the top view.
- **Control** plots a selected signal and shows tracking RMSE and peak error over ten seconds.

## iPhone roadmap

Read-only ROS 2 telemetry through Foxglove Bridge, RealityKit visualization, custom topic selection, MCAP playback and Apple Watch alerts.

## FlightDeck Linux (planned)

FlightDeck Linux is a proposed Ubuntu desktop app for monitoring ROS 2 flights and comparing controller performance across experiments. The current release includes only the iPhone app with simulated telemetry.

The desktop app would subscribe directly to ROS 2 telemetry from PX4 or Gazebo and the onboard controllers. Monitoring would be read-only, with flight control remaining on the Jetson. The proposed interface uses Qt 6 and QML, with Qt Quick 3D for the flight scene.

### Research workflow

- **Monitor a flight.** Overlay the measured and reference paths, NMPC predictions and MPPI samples alongside obstacles and waypoints. Switch between vehicles in a multi-drone experiment.
- **Investigate tracking errors.** Select a moment on the trajectory to inspect thrust, body rates, HOSM disturbance estimates, solver time and controller frequency on a shared timeline.
- **Compare experiments.** Record and replay MCAP files, compare tracking RMSE and peak error over matching flight segments, and export measurements to CSV or MATLAB.

For example, after a drone overshoots a waypoint, a researcher could replay the turn and check whether the error coincided with a solver delay or a change in estimated external force.
