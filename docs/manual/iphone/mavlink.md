# MAVLink over UDP

1. Join a trusted Wi-Fi network and find the iPhone's IPv4 address under
   Settings → Wi-Fi → network details.
2. In FlightDeck, tap the source name and then **MAVLink**. Enter the local UDP
   port (default 14550) and vehicle system ID (default 1), then tap **Start
   listening**. Allow local network access.
3. Configure an existing autopilot stream or MAVLink router to forward unicast
   telemetry to the phone's IP and port. For example, add
   `--out=udp:192.168.1.42:14550` to a MAVProxy launch, replacing the address
   with your phone's. Keep existing outputs for other ground stations.
4. Check the readings with a simulator first. Connecting to ROS 2 or tapping
   **Stop listening** in Sources closes the listener.

FlightDeck accepts unsigned MAVLink 1 and 2 common messages from autopilot
component 1. Each UDP datagram must contain complete frames. The listener sends
no heartbeat, rate requests or flight commands. Configure the sender to stream
the required messages without waiting for a client. Use unique system IDs on a
trusted network. CRC checks detect transmission errors but do not authenticate
senders. Signed frames are discarded.

| Message                                             | Instruments                                                         |
| --------------------------------------------------- | ------------------------------------------------------------------- |
| HEARTBEAT                                           | Arming state and PX4 mode, numeric custom mode for other autopilots |
| ATTITUDE, ATTITUDE_QUATERNION or ODOMETRY           | Roll, pitch and yaw heading                                         |
| LOCAL_POSITION_NED, ODOMETRY or GLOBAL_POSITION_INT | Altitude and horizontal ground speed                                |
| SYS_STATUS                                          | Battery remaining                                                   |
| GPS_RAW_INT                                         | Fix type and visible satellites                                     |

Attitude and position expire after two seconds. Other messages expire after five
seconds. Device reception still needs validation.
