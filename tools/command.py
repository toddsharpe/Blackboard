#!/usr/bin/env python3
"""Commands a node as an operator: sets devices on its blackboard, with the command frame Control's operators send.

Reads the vehicle.json tools/gen/vehicle2cpp.py writes for the node's command endpoint and each device's type. A value is a
number, true or false, or a state's name for a device that holds a machine's state.

    python3 tools/command.py build/demo/gen/vehicle.json pyro1 seq.igniter.arm=true seq.igniter.fire=true
    python3 tools/command.py build/demo/gen/vehicle.json fc1 flight.current_state=Armed
"""

import json
import socket
import struct
import sys
import time
import zlib

# Type codes in the order of src/core/type_codes.h, each with how struct packs it.
FORMATS = {"bool": "<?", "u8": "<B", "u16": "<H", "u32": "<I", "u64": "<Q", "i8": "<b", "i16": "<h", "i32": "<i", "i64": "<q", "f32": "<f", "f64": "<d"}
CODES = {name: code for code, name in enumerate(FORMATS)}


def hash_of(name):
    """The hash blackboard_id gives a name."""
    return zlib.crc32(name.encode()) & 0xFFFFFFFF


def frame(node, device, type_code, value):
    """A command frame, little endian: type 2, the node's name in 7 bytes, the time, the device's hash, the type code
    and three bytes of padding, then the value in 8 bytes."""
    header = struct.pack("<B", 2) + node.encode("ascii").ljust(7, b"\0")[:7]
    header += struct.pack("<qIB3x", time.monotonic_ns(), hash_of(device), CODES[type_code])
    return header + struct.pack(FORMATS[type_code], value).ljust(8, b"\0")


def parse(text, type_code, states):
    if text in states:
        return states.index(text)
    if type_code == "bool":
        if text not in ("true", "false", "1", "0"):
            raise ValueError
        return text in ("true", "1")
    return float(text) if type_code in ("f32", "f64") else int(text, 0)


def main():
    if len(sys.argv) < 4:
        sys.exit(f"Usage: {sys.argv[0]} <vehicle.json> <node> <device>=<value> ...")

    vehicle = json.load(open(sys.argv[1]))
    name = sys.argv[2]
    if name not in vehicle["nodes"]:
        sys.exit(f"{name} isn't a node: {', '.join(vehicle['nodes'])}")
    node = vehicle["nodes"][name]

    frames = []
    for setting in sys.argv[3:]:
        device, _, text = setting.partition("=")
        if device not in node["devices"]:
            sys.exit(f"{name} has no device {device}")
        type_code = node["devices"][device]
        try:
            value = parse(text, type_code, node["states"].get(device, []))
            frames.append((device, type_code, value, frame(name, device, type_code, value)))
        except (ValueError, struct.error):
            sys.exit(f"{text} isn't a {type_code}")

    sender = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sender.setsockopt(socket.IPPROTO_IP, socket.IP_MULTICAST_IF, socket.inet_aton("127.0.0.1"))
    sender.setsockopt(socket.IPPROTO_IP, socket.IP_MULTICAST_LOOP, 1)
    endpoint = (node["commands"]["address"], node["commands"]["port"])
    for device, type_code, value, data in frames:
        sender.sendto(data, endpoint)
        print(f"{name}: {device} = {value} ({type_code}) -> {endpoint[0]}:{endpoint[1]}")


if __name__ == "__main__":
    main()
