# 3D view

The simulation flies a figure-eight with four waypoints and two orange
obstacles. The cyan line shows the past 12 seconds. White marks the reference,
orange shows a four-second NMPC prediction and violet shows 14 MPPI samples.
These illustrative curves come from the simulator. No optimizer runs on the
phone.

**Top** looks down along the vertical axis and **Orbit** restores the angled
view. **Reset** restores the camera. Tap a line's name to hide it. The browser
preview has arrows instead of gestures.

With live telemetry the camera follows the vehicle and fits up to 180 recent
samples, recorded at most ten times per second. The grid scale updates with the
trail. The grid is a visual reference, not terrain. Losing position or
disconnecting clears the trail. There are no simulated obstacles or predictions
in a live session.

- ROS 2 uses VehicleOdometry north, east and down in metres.
- MAVLink uses LOCAL_POSITION_NED or ODOMETRY. Without them it uses
  GLOBAL_POSITION_INT, with altitude above home and a local tangent
  approximation from the first latitude and longitude. Use that for small flight
  areas.
- Both sources render east, up and south on the scene's X, Y and Z axes. The
  quadcopter is enlarged for visibility.

The native scene uses RealityKit in non-AR mode. The browser preview projects
the same simulation geometry with SwiftUI. Native rendering and live flight
integration still require device verification.
