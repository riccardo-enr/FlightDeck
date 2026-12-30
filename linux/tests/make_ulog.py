"""Regenerates flight.ulg from the ULog format specification, then checks it with pyulog.

pip install pyulog && python3 make_ulog.py flight.ulg
"""

import math
import struct
import sys

from pyulog import ULog


def message(kind, payload):
    return struct.pack("<HB", len(payload), ord(kind)) + payload


FORMATS = {
    # A nested type and an array sit before the fields FlightDeck needs, to test the offsets.
    "origin": "double lat;uint8_t[3] flags;",
    "vehicle_local_position": "uint64_t timestamp;origin ref;float x;float y;float z;float vx;float vy;float vz;bool xy_valid;bool z_valid;uint8_t[2] _padding0;",
    "vehicle_attitude": "uint64_t timestamp;float[4] q;",
    "vehicle_angular_velocity": "uint64_t timestamp;float[3] xyz;",
    "trajectory_setpoint": "uint64_t timestamp;float[3] position;",
    "vehicle_rates_setpoint": "uint64_t timestamp;float roll;float pitch;float yaw;float[3] thrust_body;",
    "vehicle_status": "uint64_t timestamp;uint8_t nav_state;uint8_t arming_state;",
}
ids = {}


def add(name, instance=0):
    ids[name, instance] = len(ids)
    return message("A", struct.pack("<BH", instance, ids[name, instance]) + name.encode())


def data(name, us, layout, *values, instance=0):
    return message("D", struct.pack("<HQ" + layout, ids[name, instance], us, *values))


def position(i, valid=True, instance=0, x=1.0):
    return data("vehicle_local_position", 5_000_000 + i * 50_000, "d3B6f2B", 47.0, 1, 2, 3,
                x, i * 0.01, -2.0, 0, 0.2, 0, valid, True, instance=instance)


head = b"".join(message("F", f"{n}:{f}".encode()) for n, f in FORMATS.items())
head += message("I", b"\x0echar[4] ver_hwTEST")
head += b"".join(add(n) for n in list(FORMATS)[1:]) + add("vehicle_local_position", 1)
SYNC = message("S", bytes([0x2F, 0x73, 0x13, 0x20, 0x25, 0x0C, 0xBB, 0x12]))


def body(first, last, damage=None):
    out = b""
    for i in range(first, last):
        us = 5_000_000 + i * 50_000
        if i == damage:
            out += b"\x00\x00\x00" + position(i)[3:] + SYNC  # length and type wiped
        else:
            out += position(i, valid=i > 0)
        out += position(i, instance=1, x=99.0)
        s = math.sqrt(0.5)
        out += data("vehicle_attitude", us, "4f", s, 0, 0, s)
        out += data("vehicle_angular_velocity", us + 5000, "3f", 0.5, 0, 0)
        out += data("trajectory_setpoint", us, "3f", 1.1, i * 0.01, -2.0)
        out += data("vehicle_rates_setpoint", us, "6f", 0.5, 0, 0, 0, 0, -0.6)
        if i % 10 == 0:
            out += data("vehicle_status", us, "2B", 14, 2)
        if i == 60:
            out += message("O", struct.pack("<H", 20)) + message("L", b"6" + struct.pack("<Q", us) + b"hello")
    return out


start = b"ULog\x01\x12\x35\x01" + struct.pack("<Q", 5_000_000)
main = head + body(0, 150, damage=75) + position(150)[:20]  # cut off by a crash
flags_size = 3 + 40
appended_at = len(start) + flags_size + len(main)
flags = message("B", bytes(8) + bytes([1]) + bytes(7) + struct.pack("<3Q", appended_at, 0, 0))
with open(sys.argv[1], "wb") as out:
    out.write(start + flags + main + body(151, 200))

log = ULog(sys.argv[1])
p = [d for d in log.data_list if d.name == "vehicle_local_position" and d.multi_id == 0][0].data
assert abs(p["y"][-1] - 1.99) < 1e-5 and p["timestamp"][-1] == 14_950_000, "pyulog disagrees"
print(len(p["x"]), "positions according to pyulog")
