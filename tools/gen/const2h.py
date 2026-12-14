"""Turns a vehicle's constants, the ones its *_const.yaml imports list, into constants.h.

Each is a constant of the Constant namespace, with the value as its file writes it. A node's program is written in
terms of them: a block's param bound to MerlinThrust is Constant::MerlinThrust there, for the compiler to find.
"""

from pathlib import Path

from model import cpp


def header(vehicle):
    """constants.h: every constant the vehicle's imports give."""
    files = ", ".join(path.name for path in vehicle.constant_files) or vehicle.manifest.name
    constants = "".join(f"\tinline constexpr auto {name} = {cpp(value)};\n" for name, value in vehicle.constants.items())
    return f"#pragma once\n\n//Generated from {files} by {Path(__file__).name}. Do not edit.\n\nnamespace Constant\n{{\n{constants}}}\n"
