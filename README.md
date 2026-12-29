# FlightDeck

A read-only SwiftUI telemetry dashboard for robotics researchers.

Version 0.1 runs entirely on simulated data. It sends no flight commands and has no connection to a vehicle.

## Run on iPhone

Open FlightDeck.xcodeproj in Xcode 16 or newer. Select an iPhone simulator running iOS 17 or newer and press Run. For a physical device, choose a signing team first.

Tap SIM to pause all three views at the same instant.

- **Dashboard** shows attitude, flight metrics and system health.
- **Trajectory** overlays simulated flight paths, NMPC predictions and MPPI samples. Toggle layers or switch to the top view.
- **Control** plots a selected signal and shows tracking RMSE and peak error over ten seconds.

## Roadmap

Read-only ROS 2 telemetry through Foxglove Bridge, RealityKit visualization, custom topic selection, MCAP playback and Apple Watch alerts.
