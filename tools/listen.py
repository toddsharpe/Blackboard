#!/usr/bin/env python3
"""Listens to one frame a node sends, a share or a telemetry, and prints its devices.

Reads the vehicle.json tools/gen/vehicle2cpp.py writes for where the frame goes and what it holds.

    python3 tools/listen.py build/demo/gen/vehicle.json fc1 fc_telemetry --every 10 --devices fc_gnc1.nav.altitude,fc_gnc1.nav.velocity
    python3 tools/listen.py build/demo/gen/vehicle.json pad1 pad_to_fc --frames 3
"""

import argparse
import json
import socket
import struct
import sys

from command import FORMATS


def main():
    parser = argparse.ArgumentParser(description="Listens to one frame a node sends and prints its devices.")
    parser.add_argument("vehicle")
    parser.add_argument("sender")
    parser.add_argument("frame")
    parser.add_argument("--frames", type=int, default=0, help="stop after this many frames; 0 for no limit")
    parser.add_argument("--every", type=int, default=1, help="print one frame in this many")
    parser.add_argument("--devices", default="", help="the devices to print, comma separated; all when left out")
    parser.add_argument("--timeout", type=float, default=0, help="give up after this many seconds with no frame; 0 to wait")
    arguments = parser.parse_args()

    vehicle = json.load(open(arguments.vehicle))
    found = [frame for frame in vehicle["frames"] if frame["sender"] == arguments.sender and frame["name"] == arguments.frame]
    if not found:
        sys.exit(f"{arguments.sender} sends no {arguments.frame}: " + ", ".join(f"{frame['sender']} {frame['name']}" for frame in vehicle["frames"]))
    frame = found[0]
    wanted = [name for name in arguments.devices.split(",") if name] or [name for name, _ in frame["devices"]]

    receiver = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    receiver.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    receiver.bind(("", frame["port"]))
    receiver.setsockopt(socket.IPPROTO_IP, socket.IP_ADD_MEMBERSHIP, socket.inet_aton(frame["address"]) + socket.inet_aton("127.0.0.1"))
    # Only this group, though other sockets on the port may have joined others. Python has no name for the option.
    receiver.setsockopt(socket.IPPROTO_IP, getattr(socket, "IP_MULTICAST_ALL", 49), 0)
    if arguments.timeout:
        receiver.settimeout(arguments.timeout)

    # The frame Control's nodes send: a 52 byte header that names the sender at byte 1, its cycle time at byte 8 and
    # the schema's hash at byte 20, then each device, little endian with no padding.
    node = arguments.sender.encode("ascii").ljust(7, b"\0")[:7]
    digest = bytes.fromhex(frame["hash"])
    first = None
    taken = 0
    while not arguments.frames or taken < arguments.frames:
        try:
            data = receiver.recv(65535)
        except socket.timeout:
            sys.exit(f"no {arguments.frame} from {arguments.sender} in {arguments.timeout} s")
        if len(data) != frame["size"] or data[0] != 0 or data[1:8] != node or data[20:36] != digest:
            continue

        time = struct.unpack_from("<q", data, 8)[0]
        values = {}
        offset = 52
        for name, type_code in frame["devices"]:
            values[name] = struct.unpack_from(FORMATS[type_code], data, offset)[0]
            offset += struct.calcsize(FORMATS[type_code])

        first = time if first is None else first
        taken += 1
        if (taken - 1) % arguments.every == 0:
            shown = " ".join(f"{name}={values[name]:.2f}" if isinstance(values[name], float) else f"{name}={values[name]}" for name in wanted)
            print(f"{arguments.sender} T+{(time - first) / 1e9:6.2f} {shown}", flush=True)


if __name__ == "__main__":
    main()
