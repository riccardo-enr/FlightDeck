"""Regenerates mavlink.tlog with pymavlink, an independent MAVLink implementation.

pip install pymavlink && python3 make_tlog.py mavlink.tlog
"""

import math
import struct
import sys

from pymavlink.dialects.v20 import common as m

out = open(sys.argv[1], "wb")
nan = math.nan
one = m.MAVLink(None, srcSystem=1, srcComponent=1)
two = m.MAVLink(None, srcSystem=2, srcComponent=1)
sent = 0


def write(link, message, t, v1=False):
    global sent
    raw = message.pack(link, force_mavlink1=v1)
    link.seq = (link.seq + 1) % 256
    if link is one:
        sent += 1
        if sent % 10 == 0:
            return  # lost on the way
    out.write(struct.pack(">Q", int(t * 1e6)) + raw)


for i in range(60):
    t = 1_700_000_000 + i * 0.05
    ms = 5000 + i * 50
    write(one, m.MAVLink_attitude_message(ms, 0.1, -0.2, 0.3, 0.4, 0.5, 0.6), t, v1=i % 2 == 0)
    write(one, m.MAVLink_local_position_ned_message(ms, 1.5, -2.5, -3.5, 0.1, 0.2, 0.3), t)
    write(one, m.MAVLink_position_target_local_ned_message(
        ms, 1, 0, 1.5, -2.4, -3.5, 0, 0, 0, 0, 0, 0, 0, 0), t)
    write(one, m.MAVLink_attitude_target_message(ms, 0, [1, 0, 0, 0], 0.1, 0.2, 0.3, 0.55), t)
    if i % 10 == 1 or i % 10 == 2:  # twice, so a dropped frame does not hide any type
        write(one, m.MAVLink_heartbeat_message(2, 12, 128 | 1, 6 << 16, 4, 3), t)
        write(one, m.MAVLink_sys_status_message(0, 0, 0, 100, 15800, 1200, 77, 0, 0, 0, 0, 0, 0), t)
        write(one, m.MAVLink_gps_raw_int_message(0, 3, 0, 0, 0, 0, 0, 0, 0, 17), t)
        write(one, m.MAVLink_estimator_status_message(0, 0x3F, 0, 0, 0, 0, 0, 0, 0, 0), t)
        write(one, m.MAVLink_vfr_hud_message(1, 1, 1, 1, 1, 1), t)  # a type FlightDeck ignores
    s = math.sqrt(0.5)
    write(two, m.MAVLink_odometry_message(
        0, 1, 12, 4, 5, -6, [s, 0, 0, s], 2, 0, 0, 0, 0, 0, [nan] * 21, [nan] * 21, 0, 0, 0), t)
