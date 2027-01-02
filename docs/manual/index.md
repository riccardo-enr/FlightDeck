# FlightDeck

Read-only flight telemetry for robotics researchers. FlightDeck never sends
flight commands.

- **[FlightDeck Linux](linux/install.md)** is a desktop app for live ROS 2 and
  MAVLink telemetry, replay and controller comparison.
- **[FlightDeck for iPhone](iphone/index.md)** is a SwiftUI dashboard
  with a simulator and live MAVLink or Foxglove Bridge telemetry.

![FlightDeck Linux showing a simulated flight with its reference, prediction and MPPI samples](linux-flight.png)

## What the Linux app does

- **Monitor a flight.** See the measured and reference paths, predictions, MPPI
  samples, obstacles and waypoints in 3D. Switch between vehicles in a
  multi-drone experiment.
- **Investigate tracking errors.** Click a moment on the trajectory to see
  thrust, body rates, HOSM force estimates, solver time and controller frequency
  at that instant, on one shared timeline.
- **Compare experiments.** Record and replay flights, compare RMSE and peak
  error over matching segments, and export to CSV.

For example, after a drone overshoots a waypoint, press **Go to peak** and check
whether a solver delay or a change in estimated force came first.

![Comparison of two simulated runs over the same reference](linux-compare.png)

Both screenshots show the built-in simulation.
