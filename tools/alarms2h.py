#!/usr/bin/env python3
"""Turns an alarms file into a header with a typedef for its StaticAlarms.

An alarms file names each alarm and whether it needs all of its conditions or any one,
then lists its conditions as <value1> <op> <value2> <persistence>:

    tumbling when_1
        Nav.Rate gt 25.0 10
        Nav.Rate lt -25.0 10
    falling when_all
        Nav.Altitude lt Nav.Apogee 20

The alarms run on the blackboard the given header declares, which state2h.py must be given
the same alarms file to build. The typedef is named after the header: NodeAlarms.h declares
NodeAlarms.

    python3 tools/state2h.py node.state NodeState.h node.alarms
    python3 tools/alarms2h.py node.alarms NodeState.h NodeAlarms.h
"""

import re
import sys
from pathlib import Path

OPS = ("gt", "gte", "lt", "lte", "eq", "ne")
WHENS = {"when_all": "all", "when_1": "one"}

# The values each integer type code holds.
INTEGERS = {
    "u8": (0, 2**8 - 1),
    "u16": (0, 2**16 - 1),
    "u32": (0, 2**32 - 1),
    "u64": (0, 2**64 - 1),
    "i8": (-(2**7), 2**7 - 1),
    "i16": (-(2**15), 2**15 - 1),
    "i32": (-(2**31), 2**31 - 1),
    "i64": (-(2**63), 2**63 - 1),
}
FLOATS = {"f32": 3.4028234663852886e38, "f64": sys.float_info.max}


def is_literal(text):
    """Whether the text is a value, not a device's name."""
    return text in ("true", "false") or text[0] in "+-.0123456789"


def cpp(text):
    """A number or an expression as C++ writes it: 10_000_000 becomes 10'000'000."""
    return re.sub(r"(?<=\d)_(?=\d)", "'", str(text))


def read_alarms(path):
    """The file's alarms: each a name, a when and its conditions. A condition holds its two values as written, and
    whether each is a value or a device's name."""
    alarms = []
    for number, line in enumerate(path.read_text().splitlines(), 1):
        fields = line.split()
        if not fields:
            continue

        if len(fields) == 2 and fields[1] in WHENS:
            alarms.append({"name": fields[0], "when": WHENS[fields[1]], "conditions": []})
            continue

        if len(fields) != 4:
            sys.exit(f"{path}:{number}: expected <alarm> when_all|when_1, or <value1> <op> <value2> <persistence>")
        if not alarms:
            sys.exit(f"{path}:{number}: a condition before any alarm")

        value1, op, value2, persistence = fields
        alarms[-1]["conditions"].append(
            {"values": (value1, value2), "literals": (is_literal(value1), is_literal(value2)), "op": op, "persistence": persistence}
        )

    return alarms


def value_name(alarm, index, side):
    """The device on one side of a condition: the one written there, or the one holding the value written there."""
    condition = alarm["conditions"][index]
    return f"alarm.{alarm['name']}_{index + 1}_value{side + 1}" if condition["literals"][side] else condition["values"][side]


def count_name(alarm, index):
    return f"alarm.{alarm['name']}_{index + 1}_count"


def parse(text, type_code):
    """The value the text gives a device of this type, or None when it isn't plainly one."""
    if type_code == "bool":
        return {"true": True, "false": False}.get(text)

    if type_code in INTEGERS:
        low, high = INTEGERS[type_code]
        signs = "+-" if low < 0 else "+"
        digits = text[1:] if text[0] in signs else text
        if not digits.isascii() or not digits.isdigit():
            return None
        value = int(text)
        return value if low <= value <= high else None

    if type_code not in FLOATS or any(c not in "+-.0123456789eE" for c in text):
        return None
    try:
        value = float(text)
    except ValueError:
        return None
    return value if abs(value) <= FLOATS[type_code] else None


def alarm_devices(alarms, types):
    """The devices the alarms add to the blackboard: each a name, a type code and a first value, or None.

    types gives the type code of each device already on the blackboard. A value takes the type of the device it is
    compared with. Nothing is checked here: StaticAlarms and the blackboard refuse what doesn't fit when it compiles.
    """
    devices = []
    for alarm in alarms:
        devices.append((f"alarm.{alarm['name']}", "bool", None))
        devices.append((f"alarm.{alarm['name']}_inhibit", "bool", None))
        devices.append((f"alarm.{alarm['name']}_alarmed", "bool", None))

        for index, condition in enumerate(alarm["conditions"]):
            texts, literals = condition["values"], condition["literals"]

            # The device a value is compared with gives it its type. With no device to go by, the value's own look.
            known = [types[text] for text, literal in zip(texts, literals) if not literal and text in types]
            for side, text in enumerate(texts):
                if literals[side]:
                    looks = "bool" if text in ("true", "false") else "i64" if text.lstrip("+-").isdigit() else "f64"
                    devices.append((value_name(alarm, index, side), known[0] if known else looks, text))

            if str(condition["persistence"]) != "1":
                devices.append((count_name(alarm, index), "u32", None))

    return devices


def alarm_arguments(alarms):
    """The static_alarm_t of each alarm, as StaticAlarms' template arguments."""
    arguments = []
    for alarm in alarms:
        conditions = []
        for index, condition in enumerate(alarm["conditions"]):
            parts = [f'"{value_name(alarm, index, 0)}"', f"AlarmOp::{condition['op']}", f'"{value_name(alarm, index, 1)}"']
            if str(condition["persistence"]) != "1":
                parts += [cpp(condition["persistence"]), f'"{count_name(alarm, index)}"']
            conditions.append(f"\t\tstatic_condition_t<{', '.join(parts)}>")

        name = f"alarm.{alarm['name']}"
        arguments.append(",\n".join([f'\tstatic_alarm_t<"{name}", "{name}_inhibit", "{name}_alarmed", AlarmWhen::{alarm["when"]}'] + conditions) + ">")

    return arguments


def main():
    if len(sys.argv) != 4:
        sys.exit(f"Usage: {sys.argv[0]} <alarms file> <blackboard header> <header>")

    path = Path(sys.argv[1])
    blackboard = Path(sys.argv[2])
    header = Path(sys.argv[3])

    alarms = alarm_arguments(read_alarms(path))
    header.write_text(
        "#pragma once\n"
        "\n"
        f"//Generated from {path.name} by {Path(__file__).name}. Do not edit.\n"
        "\n"
        '#include "core_s/StaticAlarms.h"\n'
        f'#include "{blackboard.name}"\n'
        "\n"
        f"using {header.stem} = StaticAlarms<"
        + ",\n".join([blackboard.stem] + alarms)
        + ">;\n"
    )


if __name__ == "__main__":
    main()
