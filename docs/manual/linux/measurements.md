# How measurements are made

- Tracking error is the 3D distance between position and reference at each
  position sample. The reference is interpolated.
- In exported CSV files, `timestamp_s` is Unix time, or the autopilot's own
  clock for `.ulg` logs.
- ROS 2 times are when FlightDeck received each message, so link delay is
  included.
- Controller and planner frequency are the rates of received commands and plans
  over the last second. A simulator slower than real time makes them read low.
- Comparison looks for the earliest place where run B follows the reference
  flown in run A's segment, which is trimmed to where run A has a reference. If
  the references differ by more than 25 cm on average, or run B stops before the
  end, it says so instead.
