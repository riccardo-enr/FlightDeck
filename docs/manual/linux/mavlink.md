# MAVLink

FlightDeck reads attitude, local position, position and attitude targets,
battery, GPS, estimator status and flight mode, over UDP. For a serial or TCP
link, forward it with
[mavlink-router](https://github.com/mavlink-router/mavlink-router).

- FlightDeck sends nothing, not even a heartbeat, so it cannot request streams.
  The autopilot must already be sending to its port.
- Only one program can normally listen on a port. Use a different one if
  QGroundControl has 14550.
- PX4 streams position slowly on its ground-station link. Use an onboard link,
  usually port 14540, for tracking analysis.
- Predictions, samples, solver time, HOSM force and controller frequency need
  ROS 2.
