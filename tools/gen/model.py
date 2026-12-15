"""What every converter of a Control vehicle's YAML model needs: the loader, how the files write names and types, and
how C++ writes them.

Each kind of file has a converter of its own beside this, named for the file and what it becomes: block2h.py,
share2cpp.py and so on. node2cpp.py puts a node together from them, and vehicle2cpp.py the vehicle. YAML is all any
of them reads.
"""

import re
import sys

import yaml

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

ENUM = re.compile(r"^(\w+)\.(\w+)_(State|Phase|Command)$")
ARRAY = re.compile(r"^(.+)\[(\d*)\]$")
CONDITION = re.compile(r"^(\S+)\s*(==|!=|<=|>=|<|>)\s*(.+)$")
DEVICE = re.compile(r"^[A-Za-z_]\w*(\.[A-Za-z_]\w*)+(\[\d+\])?$")
NAME = re.compile(r"^[A-Za-z_]\w*(\.\w+)*(\[\d+\])?$")
OPS = {"==": "eq", "!=": "ne", "<": "lt", "<=": "lte", ">": "gt", ">=": "gte"}
TYPE_SIZES = {"bool": 1, "u8": 1, "u16": 2, "u32": 4, "u64": 8, "i8": 1, "i16": 2, "i32": 4, "i64": 8, "f32": 4, "f64": 8}


def load(path):
    """A YAML file with every scalar left as text, so Off stays a state's name and 10_000_000 stays as written."""
    if not path.exists():
        sys.exit(f"{path}: no such file")
    return yaml.load(path.read_text(), Loader=yaml.BaseLoader) or {}


def identifier(name):
    """A name of the model as C++ can write it: nav_z for nav.z."""
    return re.sub(r"\W", "_", name)


def cpp(text):
    """A number or an expression as C++ writes it: 10_000_000 becomes 10'000'000."""
    return re.sub(r"(?<=\d)_(?=\d)", "'", str(text))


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


def literal(text, type_code):
    """A value written out for C++ as a device's type. It is braced, so a value the type can't hold doesn't compile."""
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
