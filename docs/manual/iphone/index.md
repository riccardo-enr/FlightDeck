# FlightDeck for iPhone

Version 0.4 is in development. FlightDeck starts in simulation. The native
iPhone app can receive telemetry over MAVLink UDP or ROS 2 Foxglove Bridge. It
sends no flight commands.

## Run on iPhone

Open FlightDeck.xcodeproj in Xcode 16 or newer. Select an iPhone simulator
running iOS 17 or newer and press Run. For a physical device, choose a signing
team first.

Tap the name at the top left to choose a source: ROS 2, MAVLink, a flight log or
the simulation. Every source uses the same screens.

- **Flight** shows the 3D view, instruments and vehicle status. Drag to turn the
  view and pinch to zoom. Logs add moments and a timeline.
- **Signals** plots up to four signals with a shared time cursor.
- **Compare** measures two flight logs over the same reference.

A live source keeps receiving while you look at a log. Choosing the other live
source stops it.

## Test

Run the decoder checks with a Swift toolchain on macOS or Linux.

```sh
Tests/run.sh
```

`Tests/screenshots.sh` opens every screen in the iPhone simulator and saves a
picture of each. GitHub runs both on every push and keeps the pictures as
`iphone-screenshots`.
