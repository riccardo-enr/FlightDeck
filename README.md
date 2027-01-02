# FlightDeck

[![Linux](https://github.com/riccardo-enr/FlightDeck/actions/workflows/linux.yml/badge.svg?branch=main)](https://github.com/riccardo-enr/FlightDeck/actions/workflows/linux.yml)
[![iPhone](https://github.com/riccardo-enr/FlightDeck/actions/workflows/iphone.yml/badge.svg?branch=main)](https://github.com/riccardo-enr/FlightDeck/actions/workflows/iphone.yml)
[![Docs](https://github.com/riccardo-enr/FlightDeck/actions/workflows/docs.yml/badge.svg?branch=main)](https://github.com/riccardo-enr/FlightDeck/actions/workflows/docs.yml)
[![Release](https://img.shields.io/github/v/release/riccardo-enr/FlightDeck)](https://github.com/riccardo-enr/FlightDeck/releases/latest)
[![PX4 1.18](https://img.shields.io/badge/PX4-1.18-blue)](https://riccardo-enr.github.io/FlightDeck/)
[![ROS 2 Jazzy](https://img.shields.io/badge/ROS%202-Jazzy-blue)](https://docs.ros.org/en/jazzy/)

Read-only flight telemetry for robotics researchers: live ROS 2 and MAVLink,
replay and controller comparison, on Linux and iPhone.

![FlightDeck Linux showing a simulated flight](docs/manual/linux-flight.png)

On Ubuntu 24.04:

```sh
curl -fsSL https://raw.githubusercontent.com/riccardo-enr/FlightDeck/main/install.py | python3 -
flightdeck --demo
```

**[Read the docs](https://riccardo-enr.github.io/FlightDeck/)** for everything
else. Their source is in [`docs/manual`](docs/manual/index.md).
