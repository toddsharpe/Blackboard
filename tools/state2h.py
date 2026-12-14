#!/usr/bin/env python3
"""Turns a state file into a header with a typedef for its StaticBlackboard.

A state file lists one device per line, its blackboard name then its type code:

    Engine.Thrust f32
    Engine.Rpm u16

The typedef is named after the header: NodeState.h declares NodeState. Any alarms files
given after the header add their alarms' devices to the blackboard, see alarms2h.py.

    python3 tools/state2h.py node.state NodeState.h
    python3 tools/state2h.py node.state NodeState.h node.alarms
"""

import sys
from pathlib import Path

from alarms2h import alarm_devices, cpp, parse, read_alarms

# Type code names and their types, as in src/core/type_codes.h.
TYPES = {
    "bool": "bool",
    "u8": "uint8_t",
    "u16": "uint16_t",
    "u32": "uint32_t",
    "u64": "uint64_t",
    "i8": "int8_t",
    "i16": "int16_t",
    "i32": "int32_t",
    "i64": "int64_t",
    "f32": "float",
    "f64": "double",
}


def read_devices(path):
    """Each device the file lists: its name and its type code."""
    devices = []
    for number, line in enumerate(path.read_text().splitlines(), 1):
        fields = line.split()
        if not fields:
            continue
        if len(fields) != 2:
            sys.exit(f"{path}:{number}: expected <name> <type code>")
        devices.append(tuple(fields))

    return devices


def literal(text, type_code):
    """A first value written out for C++ as the device's type. It is braced, so a value the type can't hold doesn't
    compile."""
    written = TYPES.get(type_code, type_code)
    value = parse(str(text), type_code)
    if value is None:
        return f"{written}{{{cpp(text)}}}"
    if type_code == "bool":
        return "true" if value else "false"
    if type_code in ("f32", "f64"):
        return f"{written}{{{value!r}}}"
    if type_code.startswith("u"):
        return f"{written}{{{value}u}}"
    if value == -(2**63):
        return f"{written}{{{value + 1} - 1}}"
    return f"{written}{{{value}}}"


def key(name, type_code, value=None):
    """The static_key_t of a device, with its first value when it has one. A type code this doesn't know is written
    as it stands, for the compiler to refuse."""
    if value is None:
        return f'\tstatic_key_t<"{name}", {TYPES.get(type_code, type_code)}>'
    return f'\tstatic_key_t<"{name}", {TYPES.get(type_code, type_code)}, {literal(value, type_code)}>'


def read_keys(path):
    """The static_key_t of each device the file lists."""
    return [key(name, type_code) for name, type_code in read_devices(path)]


def main():
    if len(sys.argv) < 3:
        sys.exit(f"Usage: {sys.argv[0]} <state file> <header> [<alarms file> ...]")

    state = Path(sys.argv[1])
    header = Path(sys.argv[2])
    alarms = [Path(path) for path in sys.argv[3:]]

    # Each alarms file adds its devices, and a later one may read an earlier one's.
    devices = [(name, type_code, None) for name, type_code in read_devices(state)]
    for path in alarms:
        devices += alarm_devices(read_alarms(path), {name: type_code for name, type_code, _ in devices})

    sources = " and ".join(path.name for path in [state] + alarms)
    header.write_text(
        "#pragma once\n"
        "\n"
        f"//Generated from {sources} by {Path(__file__).name}. Do not edit.\n"
        "\n"
        '#include "core_s/StaticBlackboard.h"\n'
        "\n"
        f"using {header.stem} = StaticBlackboard<\n"
        + ",\n".join(key(*device) for device in devices)
        + ">;\n"
    )


if __name__ == "__main__":
    main()
