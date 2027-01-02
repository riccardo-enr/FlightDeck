# ROS 2 topics

FlightDeck finds topics as they appear. Each one may sit under a vehicle
namespace such as `/px4_1`, and PX4 version suffixes such as `_v4` are handled.

| Shows                                          | Default topic                                                                                                    | Type                                                             |
| ---------------------------------------------- | ---------------------------------------------------------------------------------------------------------------- | ---------------------------------------------------------------- |
| Pose, body rates                               | `/fmu/out/vehicle_odometry`                                                                                      | `px4_msgs/VehicleOdometry`                                       |
| Thrust, rate setpoints, controller frequency   | `/fmu/in/vehicle_rates_setpoint`                                                                                 | `px4_msgs/VehicleRatesSetpoint`                                  |
| Controller frequency, for acceleration control | `/fmu/in/trajectory_setpoint`                                                                                    | `px4_msgs/TrajectorySetpoint`                                    |
| Health                                         | `/fmu/out/vehicle_status`, `battery_status`, `vehicle_gps_position`, `estimator_status_flags`, `timesync_status` | `px4_msgs`                                                       |
| Reference                                      | `/position_controller/reference`                                                                                 | `px4_msgs/TrajectorySetpoint`                                    |
| Reference preview                              | `/position_controller/trajectory`                                                                                | `nav_msgs/Path`                                                  |
| HOSM force, NED                                | `/wrench_observer/external_force`                                                                                | `geometry_msgs/Vector3Stamped`                                   |
| **Prediction**                                 | `/position_controller/prediction`                                                                                | `nav_msgs/Path`                                                  |
| **MPPI samples**                               | `/position_controller/samples`                                                                                   | `visualization_msgs/MarkerArray` of `LINE_STRIP`                 |
| **Solver time**, ms                            | `/position_controller/solve_time_ms`                                                                             | `std_msgs/Float64`                                               |
| **Obstacles**                                  | `/obstacles`                                                                                                     | `visualization_msgs/MarkerArray` of cubes, spheres and cylinders |
| **Waypoints**                                  | `/waypoints`                                                                                                     | `nav_msgs/Path`                                                  |
| **Explored map**                               | none, set `map`                                                                                                  | `sensor_msgs/PointCloud2` of occupied cell centres               |
| **Explored volume**, %                         | none, set `coverage`                                                                                             | `std_msgs/Float32`                                               |
| **Planner frequency**                          | none, set `plan`                                                                                                 | any, its workspace must be sourced                               |
| **True force**, ENU, N                         | none, set `true_force`                                                                                           | `geometry_msgs/Vector3`                                          |
| **True wind**, ENU, m/s                        | none, set `wind`                                                                                                 | `geometry_msgs/Vector3`                                          |
| Predicted spread, with and without steering    | `/position_mppi/cc_viz`                                                                                          | `visualization_msgs/MarkerArray` of `SPHERE`                     |

The other defaults match PX4 and
[uavlib-ros2](https://github.com/riccardo-enr/uavlib-ros2). uavlib-ros2 does not
publish the topics in bold yet, so those views stay empty until a node does.

The true force and wind are for simulations. Bridge them from Gazebo with
`ros_gz_bridge`. FlightDeck draws the force in amber over the HOSM force, to
check the estimate, and the wind as an arrow above the vehicle.

Paths and markers with an empty `frame_id`, or one containing `ned`, are read as
NED. Any other frame is read as ENU.

To rename topics, or to place vehicles that each start at their own origin, pass
`--config` with a file like
[`linux/config/example.json`](https://github.com/riccardo-enr/FlightDeck/blob/main/linux/config/example.json). Offsets are north,
east and down in metres.
