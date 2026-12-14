"""Turns a block's file, <Block>_block.yaml, into its tokens: <Block>_tokens.h.

A block's file is the one place that says what the block takes: its params, inputs, outputs and state, each with a
type. The tokens file has a named token for each, of that type, which the block's header includes inside its class
and whose names its code then uses. The header declares none of them itself.

A token has its param's or port's name, a dot written as an underscore: nav_z for nav.z. Where that can't be, because
two share a name or one has the block's own, which no member of a class may, it has the name and its kind:
Fresh_output.

A port that is an array is one token, which a block reads and writes by index, as is a port that is a list of however
many devices an entry binds. A block written for any type names the type by a letter, which its header defines before
it includes its tokens.
"""

from pathlib import Path

from model import TYPES, identifier, load

KINDS = (("param", "T_Params", "params"), ("input", "T_Input", "inputs"), ("output", "T_Output", "outputs"), ("state", "T_State", "state"))


def target(path):
    """The name of a block's tokens file, for the name of its file."""
    return path.name.replace("_block.yaml", "_tokens.h")


def tokens(vehicle, path):
    """A block's tokens as its header includes them: one for each param and port its file lists."""
    file = load(path)
    members = [identifier(item["name"]) for _, _, listed in KINDS for item in file.get(listed, [])]

    lines = []
    for kind, struct, listed in KINDS:
        for item in file.get(listed, []):
            member = identifier(item["name"])
            token = f"{member}_{kind}" if members.count(member) > 1 or member == file.get("name") else member
            type_code, count = vehicle.resolve(item["type"])
            cpp_type = TYPES.get(type_code, type_code)
            if kind == "param":
                made = f"static_param<{cpp_type}>"
            elif count == 1:
                made = f"static_{kind}<{cpp_type}>"
            else:
                made = f"static_{kind}s<{cpp_type}" + (f", {count}>" if count else ">")
            lines.append(f"static constexpr auto {token} = {made}({struct}::{member});\n")

    return (
        f"//Generated from {path.name} by {Path(__file__).name}. Do not edit.\n"
        f"//\n"
        f"//The tokens of the {file.get('name')} block, which its header includes inside its class.\n"
        + "".join(lines)
    )
