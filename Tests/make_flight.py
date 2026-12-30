"""Makes a figure-eight flight for screenshots of the iPhone app.

pip install pymavlink
python3 make_flight.py good.tlog 1        # a log; the last number scales the tracking error
python3 make_flight.py udp:127.0.0.1:14550 1    # the same flight, live
"""

import math
import socket
import struct
import sys
import time

from pymavlink.dialects.v20 import common as m

target, scale = sys.argv[1], float(sys.argv[2])
link = m.MAVLink(None, srcSystem=1, srcComponent=1)
live = target.startswith("udp:")
if live:
    _, host, port = target.split(":")
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
else:
    out = open(target, "wb")


def write(message, t):
    raw = message.pack(link)
    link.seq = (link.seq + 1) % 256
    if live:
        sock.sendto(raw, (host, int(port)))
    else:
        out.write(struct.pack(">Q", int((1_700_000_000 + t) * 1e6)) + raw)


def reference(t):
    a = 0.6 * t
    return 4 * math.sin(a), 2 * math.sin(2 * a), -2 - 0.5 * math.sin(a / 2)


for i in range(40 * 20):
    t = i / 20
    ms = 1000 + i * 50
    n, e, d = reference(t)
    bump = 0.7 * math.exp(-((t - 22) ** 2) / 0.4)  # one overshoot
    off = scale * (0.06 + 0.03 * math.sin(2.3 * t) + bump)
    ahead = reference(t + 0.01)
    vn, ve, vd = ((y - x) / 0.01 for x, y in zip((n, e, d), ahead))
    yaw = math.atan2(ve, vn)
    roll, pitch = 0.25 * math.sin(1.2 * t) + bump / 2, -0.12 + 0.08 * math.cos(1.2 * t)
    write(m.MAVLink_attitude_message(ms, roll, pitch, yaw, 0.3 * math.cos(1.2 * t), -0.1 * math.sin(1.2 * t), 0.2), t)
    write(m.MAVLink_position_target_local_ned_message(ms, 1, 0, n, e, d, 0, 0, 0, 0, 0, 0, 0, 0), t)
    write(m.MAVLink_local_position_ned_message(
        ms, n - off * math.sin(yaw), e + off * math.cos(yaw), d + off / 3, vn, ve, vd), t)
    write(m.MAVLink_attitude_target_message(ms, 0, [1, 0, 0, 0], 0, 0, 0, 0.5 + bump / 4), t)
    if i % 20 == 0:
        mode = 3 if t < 3 else 6
        write(m.MAVLink_heartbeat_message(2, 12, 128 | 1, mode << 16, 4, 3), t)
        write(m.MAVLink_sys_status_message(0, 0, 0, 100, 15800, 1200, int(88 - t / 4), 0, 0, 0, 0, 0, 0), t)
        write(m.MAVLink_gps_raw_int_message(0, 3, 0, 0, 0, 0, 0, 0, 0, 17), t)
    if live:
        time.sleep(0.05)
