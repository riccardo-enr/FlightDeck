# Signals

With the simulation, **Signals** has 22 made-up signals. Start with Flight,
NMPC, MPPI or HOSM, then tap **Signals** to change the selection. Remove a trace
before adding a fifth. Tracking RMS and maximum use the full selected window.
The MPPI cost, effective sample count and solver diagnostics are illustrative.

Choose a 5, 10 or 30 second window. Drag across the chart to pause and inspect a
sample, or step by 0.1 seconds with the arrows. **End** moves to the newest
sample. Tap **Play** to resume. The Flight screen follows the same cursor.

With a live source, filter fields by name, select traces and optionally enter
unit labels. Traces with the same unit share a vertical range. Unlabelled traces
scale independently. Unit labels do not convert values. Pinch to change the
window. Save a named layout per source with SwiftData. Saving the same name
replaces that layout.

- **ROS 2** lists numeric fields advertised over Foxglove in little-endian ROS 2
  CDR. Select fields to subscribe. Discovery covers primitive scalars and fixed
  arrays up to the first variable-length or compound field, with up to 256
  fields per channel and messages under 64 KiB. Choose the controller's actual
  published fields for live plots.
- **MAVLink** lists decoded signals as supported messages arrive, including
  attitude, ground speed, altitude, battery, arming state and GPS. It does not
  request additional streams.
- **Freeze** takes a local snapshot while reception continues. Scrub to see the
  last values and measured pose at or before that time. A dash means no sample
  within two seconds. Timestamps and Hz use local arrival time. Each trace holds
  up to 4,096 samples, so fast feeds may cover less than 30 seconds. A valid
  position and attitude are needed to see the frozen trajectory.

The browser runs the simulation in WebAssembly and keeps one temporary layout
while Signals is open. Live feeds, native charts, persistent layouts and
RealityKit still need iPhone validation.
