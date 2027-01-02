# Install

On Ubuntu 24.04:

```sh
curl -fsSL https://raw.githubusercontent.com/riccardo-enr/FlightDeck/main/install.py | python3 -
```

This installs the missing packages with `sudo`, then builds FlightDeck and adds
the `flightdeck` command and an app menu entry for your user.

When it starts, the installed FlightDeck asks GitHub for the latest release. If
there is a newer one, a bar at the top offers to install it. You can also update
by running the command again.

You get the latest
[release](https://github.com/riccardo-enr/FlightDeck/releases). For another one,
end the command with `python3 - --version 0.1.0`, or `--version main` for the
newest code.

With ROS 2 Jazzy and [px4_msgs](https://github.com/PX4/px4_msgs) built in
`~/px4/px4_ws` or `~/px4_ws`, you get ROS 2, MCAP and MAVLink. Otherwise you get
MAVLink and PX4 logs only. If you have several, such as `~/px4/px4_ws_1.18`, the
last by name is used. To choose one, end the command with
`python3 - --px4-ws ~/my_ws`.

## Build it yourself

```sh
sudo apt install build-essential cmake qt6-base-dev qt6-declarative-dev qt6-quick3d-dev \
  qt6-shadertools-dev libqt6svg6 libtomlplusplus-dev \
  qml6-module-qtquick qml6-module-qtquick-controls qml6-module-qtquick-dialogs \
  qml6-module-qtquick-layouts qml6-module-qtquick-templates qml6-module-qtquick-window \
  qml6-module-qtqml-workerscript qml6-module-qt-labs-folderlistmodel \
  qml6-module-quick3d qml6-module-quick3d-helpers
```

**With ROS 2 Jazzy**, for ROS 2, MCAP and MAVLink. Build
[px4_msgs](https://github.com/PX4/px4_msgs) from its
`release/1.18` branch first. Only PX4 1.18 is supported.

```sh
sudo apt install ros-jazzy-rosbag2-storage-mcap
source /opt/ros/jazzy/setup.bash
source ~/px4_ws/install/setup.bash    # your px4_msgs workspace
colcon build --base-paths linux
source install/setup.bash
ros2 run flightdeck_linux flightdeck
```

**Without ROS 2**, for MAVLink only:

```sh
cmake -S linux -B build -DFLIGHTDECK_ROS=OFF
cmake --build build -j
./build/flightdeck
```

## Test

```sh
colcon test --base-paths linux && colcon test-result --verbose    # or: ctest --test-dir build
```
