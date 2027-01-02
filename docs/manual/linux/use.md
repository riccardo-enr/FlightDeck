# Use

| Command                                  | Shows                                                             |
| ---------------------------------------- | ----------------------------------------------------------------- |
| `flightdeck`                             | Live ROS 2, or MAVLink on UDP port 14550 in a build without ROS 2 |
| `flightdeck --mavlink 14540`             | Live MAVLink on another UDP port                                  |
| `flightdeck --demo`                      | A simulated flight, with a second run to compare                  |
| `flightdeck --project ~/my_project`      | The open window, switched to that project. Opens one if needed    |
| `flightdeck run1.mcap log.ulg run2.tlog` | Recordings and PX4 logs. A rosbag2 directory also works           |

- In the 3D view, drag to orbit, right-drag to pan and scroll to zoom.
- In a plot, click to move the cursor or drag to select a segment. RMSE, export
  and comparison use that segment.
- **Moments** in the sidebar lists error peaks, slow solves, mode changes and
  gaps in position data. Click one to jump there, or press N and P for the next
  and previous.
- The strip at the bottom shows the whole flight's tracking error, or its
  altitude if there is no reference. Click it to move through the flight.
- Drag across a plot to measure only that part, and press Escape to clear it.
  Point at a plot to read its values there.
- Space pauses and resumes. The arrow keys step by 0.1 s. Pausing a live flight
  does not interrupt a recording.
- **Record** saves to `~/flightdeck/recordings`: ROS 2 as an MCAP rosbag2
  directory, MAVLink as a `.tlog`.
- A live flight keeps its last ten minutes in memory. Recordings have no limit.

To try the ROS 2 path without PX4, run
`ros2 run flightdeck_linux demo_publisher --ros-args -p vehicles:=2`.
