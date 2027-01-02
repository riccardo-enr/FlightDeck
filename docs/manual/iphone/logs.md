# Flight logs

In Sources, tap **Open .ulg or .tlog files**.

- Drag along the timeline, tap **Play**, or tap a moment such as an error peak
  or mode change.
- **Flight** shows RMSE and peak error for the whole flight, and **Signals** for
  the part plotted.
- If a log has no reference, **Rebuild the uavlib-ros2 figure-eight** adds the
  default one. See [PX4 logs](../linux/logs.md) for its limits.
- **Compare** takes the part of flight A shown in Signals and finds where flight
  B follows the same reference.

Logs stay open until you quit the app or swipe left on one in Sources and tap
**Close**.
