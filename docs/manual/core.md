# Shared core

`core` is C++ without Qt, ROS or networking. Both apps use it to decode MAVLink,
read `.ulg` and `.tlog` files, measure tracking error, find moments and match
runs, so they report the same numbers.

- The Linux app includes the C++ headers.
- The iPhone app calls the C functions in `core/flightdeck.h`. Xcode compiles
  `core` as part of the app.
- ROS 2 decoding is separate. Linux uses the ROS 2 libraries, and the iPhone
  reads Foxglove messages in Swift.
- The browser preview has no C++, so it runs the simulation only.
