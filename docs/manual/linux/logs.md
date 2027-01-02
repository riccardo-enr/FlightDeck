# PX4 logs

Open a `.ulg` to replay a flight or compare it with any other recording. No ROS
2 is needed.

FlightDeck recognises `.ulg`, `.tlog` and ROS 2 bags by their content, so a
renamed file opens too. A recording that is cut short or damaged opens as far as
it can be read, with a warning.

PX4 only logs position setpoints that it receives. The uavlib-ros2 rate
controllers keep their reference in ROS, so their logs have no tracking error by
default. If the flight was the uavlib-ros2 figure-eight, FlightDeck can rebuild
the reference:

```sh
flightdeck --config linux/config/uavlib-lemniscate.json mppi.ulg nmpc.ulg
```

As in uavlib-ros2's `compare_flights.py`, the figure starts when the vehicle
climbs through 1.8 m in offboard mode. The rebuilt start time depends on how
often PX4 logged position, so prefer a ROS 2 recording for fine comparisons.
Edit the file if you flew a different size or speed.

Logs do not contain predictions, MPPI samples, solver time or HOSM force.
Controller frequency is not shown, because PX4 logs only some of the setpoints.
