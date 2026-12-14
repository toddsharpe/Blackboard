#!/usr/bin/env python3
"""Turns a share file into a header with a typedef for its StaticShareSender or StaticShareReceiver.

A share file lists the devices to send or receive, in the same format as a state file:

    Engine.Thrust f32
    Engine.Rpm u16

The devices are on the blackboard the given header declares. The typedef is named after the
header: NodeShareSender.h declares NodeShareSender.

    python3 tools/share2h.py sender sender.share NodeState.h NodeShareSender.h
    python3 tools/share2h.py receiver receiver.share NodeState.h NodeShareReceiver.h
"""

import sys
from pathlib import Path

from state2h import read_keys

CLASSES = {
    "sender": "StaticShareSender",
    "receiver": "StaticShareReceiver",
}


def main():
    if len(sys.argv) != 5 or sys.argv[1] not in CLASSES:
        sys.exit(f"Usage: {sys.argv[0]} sender|receiver <share file> <blackboard header> <header>")

    share_class = CLASSES[sys.argv[1]]
    share = Path(sys.argv[2])
    blackboard = Path(sys.argv[3])
    header = Path(sys.argv[4])

    keys = read_keys(share)
    header.write_text(
        "#pragma once\n"
        "\n"
        f"//Generated from {share.name} by {Path(__file__).name}. Do not edit.\n"
        "\n"
        f'#include "core_s/{share_class}.h"\n'
        f'#include "{blackboard.name}"\n'
        "\n"
        f"using {header.stem} = {share_class}<{blackboard.stem},\n"
        + ("\tstatic_no_receipt_t,\n" if share_class == "StaticShareReceiver" else "")
        + ",\n".join(keys)
        + ">;\n"
    )


if __name__ == "__main__":
    main()
