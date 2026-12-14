#!/usr/bin/env python3
"""Turns a Control vehicle's YAML model into a program per physical node, each on a StaticBlackboard.

It assembles and translates, and checks nothing. For each node it gathers the devices the node's entries write, which
become the node's blackboard, and writes each entry of the dispatch as a template instantiated with the names, types
and values the model's files give. Whether those fit together is for the compiler to say: every class a node is built
from refuses, with a static_assert or a concept, a device that isn't on the blackboard or isn't the type it is used
as.

    python3 tools/vehicle2cpp.py src_demo/rocket_manifest.yaml build/demo/gen --namespace demo

Writes into the output directory:

    <node>.cpp     the node: its blackboard, then each entry of its dispatch as a class with init and dispatch
    <block>_tokens.h  a block's tokens, one for each param and port its file lists, at the file's own place in the
                   model: blocks/Pid_tokens.h for blocks/Pid_block.yaml. The block's header includes it in its class
    constants.h    the model's constants, which the nodes' expressions are written in
    enums.h        each state machine's states, commands and phases
    services.h     where each service's frames go: a UDP endpoint, or the name of its shared memory
    vehicle.json   each node's devices and each frame's layout, for command.py and listen.py
    report.txt     what of the model has no equivalent here

A device that is an array is one key of the blackboard, its values side by side. Each value is still a device of its
own, named by the array's name and its index, and it is by those names that shares, telemetry and commands reach them.

What goes on a node's blackboard: what its blocks write, the commands it takes, the shares it receives with their
receipts, its alarms and its machines. A share it sends, a telemetry, a gate and a block's input put nothing there;
they must find what they name. An input bound to a number, to true or false, or to a constant is no device at all:
it reads as that value.

On a node that takes commands, an operator may override each scalar a block writes, each output of a machine and
each value an alarm compares against. Such a value X is four devices: X_ctrl, which its writer writes, X_operator
and X_override, which commands set, and X, which every reader sees. The model's Mux block joins them, run right
after the writer: X is X_operator while X_override is true, and X_ctrl otherwise.

A task is a second dispatch that belongs to a node, with a blackboard of its own. It is written into its node's
program, in a namespace of its name, and runs once after each of the node's cycles. It and its node exchange devices
only through shares, which keep their names unchanged.

A block is run when a header of its name sits beside its file, Fresh.h beside Fresh_block.yaml: a class template that
takes the blackboard and four structs, its params, inputs, outputs and state. Each entry that runs the block fills
the four in from its params and binds. An input's port is to a const value, so a block can read through it and not
write.

A block's file is the one place that says what the block takes. From it comes a tokens file, a named token for each
param and port, of the type the file gives, which the block's header includes inside its class and whose names its
code then uses. The header declares none of them itself. A token has its param's or port's name, a dot written as an
underscore: nav_z for nav.z. The header is included by its path from the folder that holds the vehicle's
folder. A block's file is in the node's blocks folder or the vehicle's, or in any folder under one of them.

A port that is an array is one port, which a block reads and writes by index, as is a port that is a list of however
many devices an entry binds. A block written for any type names the type by a letter, and each entry gives the letter
a type.
"""

import argparse
import hashlib
import json
import re
import sys
import zlib
from pathlib import Path

import yaml

from alarms2h import alarm_arguments, alarm_devices, cpp
from state2h import TYPES, key, literal

ENUM = re.compile(r"^(\w+)\.(\w+)_(State|Phase|Command)$")
ARRAY = re.compile(r"^(.+)\[(\d*)\]$")
CONDITION = re.compile(r"^(\S+)\s*(==|!=|<=|>=|<|>)\s*(.+)$")
DEVICE = re.compile(r"^[A-Za-z_]\w*(\.[A-Za-z_]\w*)+(\[\d+\])?$")
VALUE = re.compile(r"^([-+]?[\d.].*|true|false)$")
OPS = {"==": "eq", "!=": "ne", "<": "lt", "<=": "lte", ">": "gt", ">=": "gte"}
TYPE_SIZES = {"bool": 1, "u8": 1, "u16": 2, "u32": 4, "u64": 8, "i8": 1, "i16": 2, "i32": 4, "i64": 8, "f32": 4, "f64": 8}


def load(path):
    """A YAML file with every scalar left as text, so Off stays a state's name and 10_000_000 stays as written."""
    if not path.exists():
        sys.exit(f"{path}: no such file")
    return yaml.load(path.read_text(), Loader=yaml.BaseLoader) or {}


def identifier(name):
    return re.sub(r"\W", "_", name)


class Model:
    def __init__(self, manifest, namespace):
        self.manifest = manifest
        self.namespace = namespace
        self.root = manifest.parent
        data = load(manifest)
        self.vehicle = data["vehicle"]
        self.entries = data["nodes"]
        self.left_out = []

        self.constants = {}
        self.types = {}
        for path in sorted((self.root / "imports").glob("*.yaml")):
            imported = load(path)
            self.constants.update(imported.get("constants", {}))
            self.types.update(imported.get("types", {}))

        self.services = {service["name"]: service for service in load(self.root / "svc" / "services_svc.yaml")["services"]}

        # Each kind of node, and the enums of each of its machines, numbered as Control numbers them.
        self.kinds = {}
        self.enums = {}
        for kind in dict.fromkeys(entry["node"] for entry in self.entries):
            node = load(self.root / "nodes" / kind / f"{kind}_node.yaml")
            self.kinds[kind] = node
            for item in node["dispatch"]:
                if "machine" not in item:
                    continue
                machine = load(self.find(kind, "sm", f"{item['machine']}_sm.yaml"))
                self.enums[f"{kind}.{item['machine']}_State"] = [state["name"] for state in machine.get("states", [])]

                # Commands: none, then each trigger's, then each timeout's, in the order first written.
                raised = [trigger["command"] for trigger in machine.get("triggers", [])]
                raised += [step["timeout"] for state in machine.get("states", []) for step in state.get("sequence", []) if "timeout" in step]
                self.enums[f"{kind}.{item['machine']}_Command"] = list(dict.fromkeys(["NoCmd"] + raised))
                if "phases" in machine:
                    self.enums[f"{kind}.{item['machine']}_Phase"] = ["None"] + list(machine["phases"])

    def shared(self, service):
        """Whether a service goes through shared memory, not a socket."""
        return self.services.get(service, {}).get("shared") == "true"

    def find(self, kind, folder, name):
        """A file of the model: the node's own when it has one, the vehicle's otherwise."""
        own = self.root / "nodes" / kind / folder / name
        return own if own.exists() else self.root / folder / name

    def find_block(self, kind, block):
        """A block's file: the node's own when it has one, the vehicle's otherwise, in whatever folder under blocks."""
        name = f"{block}_block.yaml"
        for folder in (self.root / "nodes" / kind / "blocks", self.root / "blocks"):
            found = sorted(folder.rglob(name))
            if found:
                return found[0]
        return self.root / "blocks" / name

    def qualify(self, text):
        """An expression with each constant of the model named in full, for where a name of its own would hide it: a
        block's param is often bound to the constant of the same name."""
        return re.sub(r"(?<![\w.:])[A-Za-z_]\w*", lambda found: f"Constant::{found.group(0)}" if found.group(0) in self.constants else found.group(0), text)

    def is_value(self, text):
        """Whether what an input is bound to is a value and not a device: a number, true or false, or a constant."""
        return isinstance(text, str) and (bool(VALUE.match(text.strip())) or text.strip() in self.constants)

    def tokens(self, path):
        """A block's tokens as its header includes them: one for each param and port its file lists, of the type the
        file gives. A token has its param's or port's name. Where that can't be, because two share a name or one has
        the block's own, which no member of a class may, it has the name and its kind: Fresh_output."""
        file = load(path)
        kinds = (("param", "T_Params", "params"), ("input", "T_Input", "inputs"), ("output", "T_Output", "outputs"), ("state", "T_State", "state"))
        members = [identifier(item["name"]) for _, _, listed in kinds for item in file.get(listed, [])]

        lines = []
        for kind, struct, listed in kinds:
            for item in file.get(listed, []):
                member = identifier(item["name"])
                token = f"{member}_{kind}" if members.count(member) > 1 or member == file.get("name") else member
                type_code, count = self.resolve(item["type"])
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

    def resolve(self, text):
        """A type as a type code and a count: 1 for a scalar, N for an array, None for a list. A type the model
        doesn't give stays as written."""
        text = text.strip()
        count = 1
        array = ARRAY.match(text)
        if array:
            text = array.group(1)
            count = int(array.group(2)) if array.group(2) else None
        while text in self.types:
            text = self.types[text]
        return ("u32" if ENUM.match(text) else text), count

    def expand(self, name, type_text):
        """The devices a name and type stand for: one, or one for each element of an array."""
        type_code, count = self.resolve(type_text)
        if count == 1:
            return [(name, type_code)]
        return [(f"{name}[{index}]", type_code) for index in range(count or 0)]

    def schema(self, devices):
        """A frame's schema as Control writes it: each alias and enum its devices use, then each device's type and name."""
        declarations = []

        def declare(text):
            array = ARRAY.match(text)
            text = array.group(1) if array else text
            if text in self.types:
                declare(self.types[text])
                declaration = f"t:{self.types[text]}:{text}"
            elif text in self.enums:
                declaration = f"e:[{'|'.join(self.enums[text])}]:{text}"
            else:
                return
            if declaration not in declarations:
                declarations.append(declaration)

        for device in devices:
            if self.resolve(device["type"]) != ("bool", 1):
                declare(device["type"].strip())
        return ";".join(declarations + [f"{device['type'].strip()}:{device['name']}" for device in devices])


class Node:
    """One physical node, or one task of a node: the devices on its blackboard, and the code of each entry of its
    dispatch."""

    def __init__(self, model, kind, name, file, overrides=None, parent=None):
        self.model = model
        self.kind = kind
        self.name = name
        self.file = file
        self.overrides = overrides or {}
        self.parent = parent  # the node a task belongs to
        self.tasks = [] if parent else [
            Node(model, kind, task, load(model.root / "nodes" / kind / "task" / f"{task}_task.yaml"), parent=self) for task in file.get("tasks", [])
        ]
        self.overridable = any("commands" in item for item in self.file["dispatch"])
        self.command_service = None

        self.state = []     # each device as its name, its type code and its first value, in the order written
        self.board = []     # the blackboard's keys in that order: a device each, or an array of so many
        self.types = {}     # name -> the type code it was first written as
        self.declared = {}  # name -> the enum it was written as
        self.includes = set()
        self.objects = []   # declarations
        self.inits = []     # expressions that must be true
        self.runs = []      # statements of one cycle
        self.frames = []
        self.specs = set()
        self.written_as = {}  # a value an operator may override -> the device its writer writes
        self.pending = []     # the values written since the last entry's Muxes were made

        # A block a machine's phase names runs only while that phase's flag is true.
        self.gated = {}
        for item in self.file["dispatch"]:
            if "machine" in item:
                machine = load(model.find(self.kind, "sm", f"{item['machine']}_sm.yaml"))
                for names in machine.get("phases", {}).values():
                    for name in names:
                        self.gated[name] = f"{item['machine']}.enabled.{name}"

        # An alarm's values and a machine's take the type of the device they meet, which a later entry may write. So
        # their code waits until every entry's devices are gathered: the alarms' first, as a machine may read them.
        later = []
        for item in self.file["dispatch"]:
            if "alarms" in item or "machine" in item:
                if "machine" in item:
                    self.machine_devices(item["machine"])
                later.append((len(self.runs), len(self.objects), len(self.inits), item, self.take()))
            else:
                self.entry(item)
        code = {index: self.alarms(item["alarms"]) for index, (_, _, _, item, _) in enumerate(later) if "alarms" in item}
        code.update({index: self.machine(item["machine"], written) for index, (_, _, _, item, written) in enumerate(later) if "machine" in item})
        for index in reversed(range(len(later))):
            run, obj, init, _, _ = later[index]
            self.objects.insert(obj, code[index][0])
            self.inits.insert(init, code[index][1])
            self.runs.insert(run, code[index][2])

    def leave_out(self, text):
        self.model.left_out.append(f"{self.name}: {text}")

    def add(self, name, type_text, value=None):
        """Puts a device on the blackboard, or an array of them, for whatever writes it. Returns each device's name and
        type code."""
        enum = type_text.strip()
        while enum in self.model.types:
            enum = self.model.types[enum]
        expanded = self.model.expand(name, type_text)

        # An array is one key of the blackboard, its values side by side, and a device for each of them.
        if expanded:
            entry = (name, expanded[0][1], value, None if len(expanded) == 1 else len(expanded))
            if (entry[0], entry[1], entry[3]) not in [(known[0], known[1], known[3]) for known in self.board]:
                self.board.append(entry)
        for device, type_code in expanded:
            if (device, type_code) not in [(known, code) for known, code, _ in self.state]:
                self.state.append((device, type_code, value))
            self.types.setdefault(device, type_code)
            if enum in self.model.enums:
                self.declared[device] = enum
        return expanded

    def add_value(self, name, type_text, value=None):
        """Puts on the blackboard a value an operator may override: what every reader sees, what was computed, the
        operator's value, and whether the operator's is used. Returns the device its writer writes, with its type
        code: what was computed. An array, or a value on a node that takes no commands, is one plain device."""
        expanded = self.model.expand(name, type_text)
        if not self.overridable or len(expanded) != 1:
            return self.add(name, type_text, value)

        device, type_code = expanded[0]
        self.add(name, type_text)
        self.add(f"{device}_ctrl", type_code, value)
        self.add(f"{device}_override", "bool")
        self.add(f"{device}_operator", type_code)
        self.written_as[device] = f"{device}_ctrl"
        self.pending.append((device, type_code))
        return [(f"{device}_ctrl", type_code)]

    def take(self):
        """The values written since this was last asked, which the entry that wrote them makes Muxes for."""
        written, self.pending = self.pending, []
        return written

    def muxes(self, written, time="time"):
        """The Mux of each value, as object, init and run code: the model's Mux block, bound to the value's four
        devices."""
        objects, inits, runs = [], [], []
        if written:
            header = self.model.find_block(self.kind, "Mux").with_name("Mux.h")
            self.includes.add(header.resolve().relative_to(self.model.root.resolve().parent).as_posix())
        for device, type_code in written:
            variable = f"mux_{identifier(device)}"
            cpp_type = TYPES.get(type_code, type_code)
            objects.append(
                f"//override: {device}\n"
                f"struct {variable}_input_t\n{{\n"
                f'\tstatic constexpr static_port_t<const {cpp_type}, "{device}_ctrl"> Value1 = {{}};\n'
                f'\tstatic constexpr static_port_t<const {cpp_type}, "{device}_operator"> Value2 = {{}};\n'
                f'\tstatic constexpr static_port_t<const bool, "{device}_override"> Select = {{}};\n'
                f"}};\n"
                f"struct {variable}_output_t\n{{\n"
                f'\tstatic constexpr static_port_t<{cpp_type}, "{device}"> Value = {{}};\n'
                f"}};\n"
                f"static Block::Mux<State, static_none_t, {variable}_input_t, {variable}_output_t, static_none_t> {variable};"
            )
            inits.append(f"{variable}.init(state)")
            runs.append(f"{variable}.dispatch({time});")
        return objects, inits, runs

    def keys(self, devices):
        """The static_key_t of each device, given as a name and a type code."""
        return ",\n".join(key(name, type_code) for name, type_code in devices)

    def is_device(self, text):
        """Whether a value in a condition is a device's name: one on the blackboard, or a dotted name, which only a
        device has."""
        return text in self.types or bool(DEVICE.match(text))

    def expression(self, text, other):
        """A value as C++ writes it. A state's name stands for that state of the machine the other side holds."""
        text = str(text).strip()
        enum = self.declared.get(other, "")
        if text in self.model.enums.get(enum, []):
            return f"static_cast<uint32_t>({enum.replace('.', '::')}::{text})"
        return cpp(text)

    def typed(self, text, device):
        """A value written out as the type of the device it is compared with or set to, when that device is known."""
        written = self.expression(text, device)
        return literal(written, self.types[device]) if device in self.types else written

    def entry(self, item):
        if "block" in item:
            self.block(item)
        elif "commands" in item:
            self.commands(item["commands"])
        elif "share_rx" in item:
            self.share_rx(item["share_rx"])
        elif "share_tx" in item:
            self.share_tx(item["share_tx"])
        elif "telemetry" in item:
            self.telemetry(item["telemetry"])
        else:
            sys.exit(f"{self.name}: can't read the dispatch entry {item}")

    def block(self, item):
        block = item["block"]
        instance = item.get("name", block)
        bind = {**item.get("bind", {}), **self.overrides.get(instance, {})}
        path = self.model.find_block(self.kind, block)
        file = load(path)

        # A block written for any type names it by a letter, which each entry gives a type for.
        generic = item.get("types", {})

        def type_of(port):
            array = ARRAY.match(port["type"].strip())
            base = array.group(1) if array else port["type"].strip()
            return generic.get(base, base) + (f"[{array.group(2)}]" if array else "")

        # The block's four structs: a constant for each param, and a port for each input, output and state. A param
        # the entry doesn't give and the block has no default for is left out, for the block to miss.
        params = []
        for param in file.get("params", []):
            text = bind.get(param["name"], param.get("default"))
            if text is not None:
                type_code, _ = self.model.resolve(type_of(param))
                params.append(f"\tstatic constexpr {TYPES.get(type_code, type_code)} {identifier(param['name'])} = {literal(self.model.qualify(cpp(text)), type_code)};")

        def ports(listed, kind):
            lines = []
            for port in listed:
                # An input or output is a device by the port's own name unless the entry binds it to another. A block's
                # state is a device of its own, under the instance's name. The block writes its outputs and its state,
                # which puts them on the blackboard; its inputs it must find there.
                bound = f"{instance}.{port['name']}" if kind == "state" else bind.get(port["name"], port["name"])
                type_text = type_of(port)
                type_code, count = self.model.resolve(type_text)
                cpp_type = TYPES.get(type_code, type_code)
                member = identifier(port["name"])

                # An input's port is to a const value, so the block can read through it and not write.
                held = f"const {cpp_type}" if kind == "input" else cpp_type
                if count is None:
                    # A list is an array of however many devices the entry binds.
                    names = bound if isinstance(bound, list) else [bound]
                    lines.append(f"\tstatic constexpr static_ports_t<{held}" + "".join(f', "{name}"' for name in names) + f"> {member} = {{}};")
                    continue
                if kind == "input" and count == 1 and self.model.is_value(bound):
                    # An input the entry gives a value, not a device, reads as that value.
                    lines.append(f"\tstatic constexpr static_constant_t<{cpp_type}> {member} = {{ {literal(self.model.qualify(cpp(bound)), type_code)} }};")
                    continue
                if kind == "input":
                    devices = self.model.expand(bound, type_text)
                else:
                    devices = self.add_value(bound, type_text) if kind == "output" else self.add(bound, type_text)
                if count == 1:
                    lines.append(f'\tstatic constexpr static_port_t<{held}, "{devices[0][0]}"> {member} = {{}};')
                    continue

                # An array is one port, which a block reads and writes by index.
                lines.append(f"\tstatic constexpr static_ports_t<{held}" + "".join(f', "{device}"' for device, _ in devices) + f"> {member} = {{}};")
            return lines

        structs = {
            "params_t": params,
            "input_t": ports(file.get("inputs", []), "input"),
            "output_t": ports(file.get("outputs", []), "output"),
            "state_t": ports(file.get("state", []), "state"),
        }

        # Whether the block runs or not, an operator can still override what it would write.
        mux_objects, mux_inits, mux_runs = self.muxes(self.take(), "0" if block == "Cycle" else "time")
        header = path.with_name(f"{block}.h")
        if not header.exists():
            self.leave_out(f"block {instance}: no {block}.h beside {path.name}, so it does not run")
            self.objects += mux_objects
            self.inits += mux_inits
            self.runs += mux_runs
            return

        variable = f"block_{identifier(instance)}"
        prefix = identifier(instance)
        self.includes.add(header.resolve().relative_to(self.model.root.resolve().parent).as_posix())
        declared = "".join(f"struct {prefix}_{name}\n{{\n" + "".join(f"{line}\n" for line in lines) + "};\n" for name, lines in structs.items())
        self.objects.append(
            f"//block: {instance}\n{declared}"
            f"static Block::{block}<State, {prefix}_params_t, {prefix}_input_t, {prefix}_output_t, {prefix}_state_t> {variable};"
        )
        self.objects += mux_objects
        self.inits += [f"{variable}.init(state)"] + mux_inits
        if block == "Cycle":
            # The cycle's time is read after its Mux, as every reader's is.
            self.runs += [f"{variable}.dispatch(0);"] + mux_runs + ['const nano_t time = state.get<"CycleTime">();']
        elif instance in self.gated:
            self.runs += [f'if (state.get<"{self.gated[instance]}">())\n\t{variable}.dispatch(time);'] + mux_runs
        else:
            self.runs += [f"{variable}.dispatch(time);"] + mux_runs

    def commands(self, name):
        file = load(self.model.find(self.kind, "commands", f"{name}.yaml"))
        for command in file.get("commands", []):
            self.add(command["name"], command["type"])
        self.add("rx.commands.valid", "u32")
        self.add("rx.commands.invalid", "u32")
        self.add("rx.rejected", "u32")

        self.command_service = file["service"]
        self.includes.add("core_s/StaticCmdReceiver.h")
        self.objects.append(f'//commands: {name}\nstatic StaticCmdReceiver<State, "rx.commands.valid", "rx.commands.invalid", "rx.rejected"> commands;')
        self.inits.append(f'commands.init(state, Service::{file["service"]}, "{self.name}")')
        self.runs.append("commands.dispatch(time);")

    def share(self, name):
        file = load(self.model.find(self.kind, "share", f"{name}_share.yaml"))
        link = f"_{file['link']}" if "link" in file else ""
        return file, link

    def spec(self, sender, name, file):
        """Declares a frame's spec, what marks a frame as this one, and returns its name with the frame's facts."""
        if file.get("pack_bools") == "true":
            sys.exit(f"{self.name}: {name} packs its bools eight to a byte, which can't be written here")

        text = self.model.schema(file["devices"])
        digest = hashlib.md5(text.encode("ascii")).digest()

        # Raw DEFLATE, padded to whole fragments of 16 bytes: a frame carries one, the next frame the next.
        deflate = zlib.compressobj(9, zlib.DEFLATED, -15)
        stream = deflate.compress(text.encode("ascii")) + deflate.flush()
        stream += bytes(-len(stream) % 16)
        size = 52 + sum(TYPE_SIZES.get(type_code, 0) for device in file["devices"] for _, type_code in self.model.expand(device["name"], device["type"]))

        variable = f"{identifier(sender)}_{identifier(name)}"
        facts = {"schema": text, "hash": digest.hex(), "size": size, "fragments": len(stream) // 16, "stream": stream.hex()}
        if variable in self.specs:
            return f"spec_{variable}", facts

        # Declared once, though the node may send the frame to several others.
        self.specs.add(variable)
        rows = [", ".join(f"0x{byte:02x}" for byte in stream[row:row + 16]) for row in range(0, len(stream), 16)]
        self.objects.append(
            f"//{name} from {sender}: {size} bytes, {text}\n"
            f"static constexpr uint8_t schema_{variable}[] =\n{{\n" + "".join(f"\t{row},\n" for row in rows) + "};\n"
            f'static constexpr share_spec_t spec_{variable} = {{ "{sender}", {{ {", ".join(f"0x{byte:02x}" for byte in digest)} }}, schema_{variable}, {len(stream) // 16} }};'
        )
        return f"spec_{variable}", facts

    def share_rx(self, item):
        name = item["share"]
        file, link = self.share(name)

        # Who sends it: a task's node, a node's task, or another node. A node and its task share names unchanged;
        # another node's fields take its name in front.
        if self.parent:
            sender, prefix = self.parent.name, ""
        elif item["node"] in [task.name for task in self.tasks]:
            sender, prefix = item["node"], ""
        else:
            sender, prefix = item["node"], f"{item['node']}."

        # What it receives is its to write, so each goes on the blackboard, with the receipt. Only a socket can bring a
        # frame that isn't the share's, so only then is there a count of them.
        devices = []
        for device in file["devices"]:
            devices += self.add(prefix + device["name"], device["type"])
        service = f"{sender}_to_{self.name}{link}"
        receipt = [f"rx.{sender}.{name}.{field}" for field in ("count", "time", "stamp", "connected")]
        self.add(receipt[0], "u32")
        self.add(receipt[1], "i64")
        self.add(receipt[2], "i64")
        self.add(receipt[3], "bool")
        if not self.model.shared(service):
            receipt.append("rx.rejected")
            self.add("rx.rejected", "u32")

        spec, _ = self.spec(sender, name, file)
        variable = f"rx_{identifier(sender)}_{identifier(name)}"
        self.includes.add("core_s/StaticShareReceiver.h")
        self.objects.append(
            f"//share_rx: {name} from {sender}\n"
            f"static StaticShareReceiver<State,\n"
            "\tstatic_receipt_t<" + ", ".join(f'"{field}"' for field in receipt) + ">,\n"
            f"{self.keys(devices)}> {variable};"
        )
        self.inits.append(f"{variable}.init(state, Service::{service}, {spec}, {cpp(file['period'])})")
        self.runs.append(f"{variable}.dispatch(time);")

    def sender(self, variable, comment, file, devices, service, frame, kind):
        """A frame this node sends: on its period and phase, while its gates are all true."""
        due = f"static_schedule_t<period, {cpp(file['period'])}, {cpp(file.get('phase', '0'))}>::due(time)"
        if file.get("gates"):
            due += " && static_gates_t<" + ", ".join(f'"{gate}"' for gate in file["gates"]) + ">::open(state)"
        spec, facts = self.spec(self.name, frame, file)

        self.includes.add("core_s/StaticShareSender.h")
        self.objects.append(f"//{comment}\nstatic StaticShareSender<State,\n{self.keys(devices)}> {variable};")
        self.inits.append(f"{variable}.init(state, Service::{service}, {spec}, {cpp(file['period'])})")
        self.runs.append(f"if ({due})\n\t{variable}.dispatch(time);")
        found = self.model.services.get(service, {})
        self.frames.append({
            "sender": self.name, "name": frame, "kind": kind, "service": service,
            "address": found.get("address"), "port": int(found.get("port", 0)), **facts,
            "devices": [[name, type_code] for name, type_code in devices],
        })

    def share_tx(self, item):
        name = item["share"]
        file, link = self.share(name)
        devices = [pair for device in file["devices"] for pair in self.model.expand(device["name"], device["type"])]

        # Who takes it: a task's node, or whichever node or task the entry names.
        receiver = self.parent.name if self.parent else item["node"]
        variable = f"tx_{identifier(receiver)}_{identifier(name)}"
        self.sender(variable, f"share_tx: {name} to {receiver}", file, devices, f"{self.name}_to_{receiver}{link}", name, "share")

    def telemetry(self, name):
        file = load(self.model.find(self.kind, "telem", f"{name}_telem.yaml"))
        devices = [pair for device in file["devices"] for pair in self.model.expand(device["name"], device["type"])]
        self.sender(f"telem_{identifier(name)}", f"telemetry: {name}", file, devices, file["service"], name, "telemetry")

    def alarms(self, name):
        """The alarms of one entry, as its object, init and run code. Puts the alarms' devices on the blackboard."""
        alarms = []
        for alarm in load(self.model.find(self.kind, "alarms", f"{name}.yaml")).get("alarms", []):
            conditions = []
            for condition in alarm.get("when_all") or alarm.get("when_1") or []:
                texts = [str(condition["value1"]).strip(), str(condition["value2"]).strip()]
                literals = tuple(not self.is_device(text) for text in texts)
                values = tuple(self.expression(text, texts[1 - side]) if literals[side] else text for side, text in enumerate(texts))
                conditions.append({"values": values, "literals": literals, "op": condition["op"], "persistence": condition["persistence"]})
            alarms.append({"name": alarm["name"], "when": "all" if "when_all" in alarm else "one", "conditions": conditions})

        # A value an alarm compares against is one an operator may override. Its first value is what was computed.
        for device, type_code, value in alarm_devices(alarms, self.types):
            if value is None:
                self.add(device, type_code)
            else:
                self.add_value(device, type_code, value)
        mux_objects, mux_inits, mux_runs = self.muxes(self.take())

        watched = "".join(f', "alarm.{alarm["name"]}"' for alarm in alarms)
        self.includes.update(["core_s/StaticAlarms.h", "core_s/StaticWatch.h"])
        objects = f"//alarms: {name}\nstatic StaticAlarms<" + ",\n".join(["State"] + alarm_arguments(alarms)) + f"> alarms;\nstatic StaticWatch<State{watched}> watch;"
        init = 'alarms.init(state) && watch.init(state, "' + self.name + '")'
        return "\n\n".join([objects] + mux_objects), " && ".join([init] + mux_inits), "\n".join(["alarms.dispatch(time);", "watch.dispatch(time);"] + mux_runs)

    def machine_devices(self, name):
        """A machine's own devices: where it is, its command buffer, its phase flags and its outputs."""
        file = load(self.model.find(self.kind, "sm", f"{name}_sm.yaml"))
        self.add(f"{name}.current_state", f"{self.kind}.{name}_State")
        self.add(f"{name}.previous_state", f"{self.kind}.{name}_State")
        self.add(f"{name}.pending", f"{self.kind}.{name}_Command")
        self.add(f"{name}.tick", "u32")
        self.add(f"{name}.state_entry_time", "i64")
        if "phases" in file:
            self.add(f"{name}.current_phase", f"{self.kind}.{name}_Phase")
            for names in file["phases"].values():
                for enabled in names:
                    self.add(f"{name}.enabled.{enabled}", "bool")
        for output in file.get("outputs", []):
            self.add_value(f"{name}.{output['name']}", output["type"])

    def machine(self, name, written):
        """A machine's tables and the class that runs them, as the object, init and run code of its entry, with the
        Mux of each output it writes. States, commands and phases are written by name, for the compiler to find in
        the machine's enums."""
        file = load(self.model.find(self.kind, "sm", f"{name}_sm.yaml"))
        enum = f"{self.kind}::{name}"

        triggers = []
        for trigger in file.get("triggers", []):
            tests = []
            for text in trigger.get("when_all") or trigger.get("when_1") or []:
                found = CONDITION.match(str(text).strip())
                if not found:
                    tests.append(cpp(text))
                    continue
                left, op, right = (part.strip() for part in found.groups())
                value = f'b.get<"{right}">()' if self.is_device(right) else self.typed(right, left)
                tests.append(f'alarm_compare(AlarmOp::{OPS[op]}, b.get<"{left}">(), {value})')
            joined = (" && " if "when_all" in trigger else " || ").join(tests) or "false"
            triggers.append(f"\t{{ uint32_t({enum}_Command::{trigger['command']}), [](const State& b) {{ return {joined}; }} }},  //{trigger['name']}")

        transitions = []
        steps = []
        for state in file.get("states", []):
            here = f"uint32_t({enum}_State::{state['name']})"
            for command, target in state.get("transitions", {}).items():
                transitions.append(f"\t{{ {here}, uint32_t({enum}_Command::{command}), uint32_t({enum}_State::{target}) }},")
            for step in state.get("sequence", []):
                tick = "static_step_t<State>::every_tick" if step["time"] == "*" else f"static_ticks_t<{cpp(step['time'])}, period>::value"
                # An output an operator may override is set where the machine writes it, not where readers see it.
                targets = [(self.written_as.get(f"{name}.{output}", f"{name}.{output}"), value) for output, value in step.get("set", {}).items()]
                sets = "".join(f' b.set<"{target}">({self.typed(value, target)});' for target, value in targets)
                timeout = f"uint32_t({enum}_Command::{step['timeout']})" if "timeout" in step else "0"
                steps.append(f"\t{{ {here}, {tick}, " + (f"[](State& b) {{{sets} }}" if sets else "nullptr") + f", {timeout} }},")

        # The phase devices: which phase each state is in, and each flag true in the phases that name it.
        phase = "nullptr"
        tables = ""
        if "phases" in file:
            of_state = ", ".join(f"uint32_t({enum}_Phase::{state.get('phase', 'None')})" for state in file.get("states", []))
            tables = f"static constexpr uint32_t {name}_phases[] = {{ {of_state} }};\n"
            flags = ""
            for enabled in dict.fromkeys(flag for names in file["phases"].values() for flag in names):
                during = " || ".join(f"phase == uint32_t({enum}_Phase::{phase_name})" for phase_name, names in file["phases"].items() if enabled in names)
                flags += f'\t\tb.set<"{name}.enabled.{enabled}">({during});\n'
            phase = (
                "[](State& b, const uint32_t state)\n\t{\n"
                f"\t\tconst uint32_t phase = {name}_phases[state];\n"
                f'\t\tb.set<"{name}.current_phase">(phase);\n'
                f"{flags}\t}}"
            )

        def table(kind, rows, variable):
            if not rows:
                return "", "nullptr, 0"
            return f"static constexpr {kind} {variable}[] =\n{{\n" + "\n".join(rows) + "\n};\n", f"{variable}, std::size({variable})"

        trigger_table, trigger_use = table("static_trigger_t<State>", triggers, f"{name}_triggers")
        transition_table, transition_use = table("static_transition_t", transitions, f"{name}_transitions")
        step_table, step_use = table("static_step_t<State>", steps, f"{name}_steps")
        names = ", ".join(f'"{state}"' for state in self.model.enums[f"{self.kind}.{name}_State"])
        self.includes.update(["core_s/StaticStateMachine.h", "core_s/StaticWatch.h"])
        objects = (
            f"//machine: {name}\n"
            f"{trigger_table}{transition_table}{step_table}{tables}"
            f"static constexpr static_machine_t<State> {name}_machine =\n{{\n"
            f"\t{trigger_use},\n\t{transition_use},\n\t{step_use},\n\t{phase}\n}};\n"
            f"static constexpr const char* {name}_states[] = {{ {names} }};\n"
            f'static StaticStateMachine<State, "{name}.current_state", "{name}.previous_state", "{name}.pending", "{name}.tick", "{name}.state_entry_time"> machine_{name};\n'
            f'static StaticStateWatch<State, "{name}.current_state"> watch_{name};'
        )
        init = f'machine_{name}.init(state, {name}_machine) && watch_{name}.init(state, "{self.name}", "{name}", {name}_states, std::size({name}_states))'
        mux_objects, mux_inits, mux_runs = self.muxes(written)
        return "\n\n".join([objects] + mux_objects), " && ".join([init] + mux_inits), "\n".join([f"machine_{name}.dispatch(time);", f"watch_{name}.dispatch(time);"] + mux_runs)

    def body(self):
        """The length of its cycle, its blackboard, and each entry's objects."""
        devices = ",\n".join(
            key(name, type_code, value) if count is None else f'\tstatic_array_t<"{name}", {TYPES.get(type_code, type_code)}, {count}>'
            for name, type_code, value, count in self.board
        )
        objects = "\n\n".join(self.objects)
        return (
            f"//The length of its cycle, which its files call period.\n"
            f"static constexpr nano_t period = {cpp(self.file['period'])};\n"
            f"\n"
            f"//Its blackboard. A struct, so that what is built on it carries this short name and not its list of devices.\n"
            f"struct State : StaticBlackboard<\n{devices}>\n"
            f"{{\n"
            f"}};\n"
            f"\n"
            f"static constinit State state;\n"
            f"\n"
            f"{objects}\n"
        )

    def task_code(self):
        """A task: its blackboard and its entries in a namespace of its name, with an init and a dispatch for its
        node's program to call."""
        inits = "\n".join(f"\tok = ok && {init};" for init in self.inits)
        runs = "\n".join("\t" + line for run in self.runs for line in run.split("\n"))
        text = (
            f"{self.body()}"
            f"\n"
            f"static bool init()\n"
            f"{{\n"
            f"\tbool ok = true;\n"
            f"{inits}\n"
            f"\treturn ok;\n"
            f"}}\n"
            f"\n"
            f"//One pass of the task. The time is its node's cycle time.\n"
            f"static void dispatch(const nano_t time)\n"
            f"{{\n"
            f"{runs}\n"
            f"}}\n"
        )
        indented = "\n".join("\t" + line if line else line for line in text.rstrip("\n").split("\n"))
        return (
            f"//task: {self.name}, of {self.parent.name}. {len(self.state)} devices on a blackboard of its own. It runs once after each of the\n"
            f"//node's cycles, and exchanges devices with the node only through shares.\n"
            f"namespace {identifier(self.name)}\n{{\n{indented}\n}}\n"
        )

    def code(self):
        includes = "\n".join(f'#include "{include}"' for include in sorted(self.includes.union(*(task.includes for task in self.tasks))))
        tasks = "".join(f"\n{task.task_code()}" for task in self.tasks)
        inits = "\n".join([f"\tok = ok && {init};" for init in self.inits] + [f"\tok = ok && {identifier(task.name)}::init();" for task in self.tasks])
        runs = "\n".join(["\t\t" + line for run in self.runs for line in run.split("\n")] + [f"\t\t{identifier(task.name)}::dispatch(time);" for task in self.tasks])
        return (
            f"//Generated from {self.model.manifest.name} by {Path(__file__).name}. Do not edit.\n"
            f"//\n"
            f"//{self.name}, a {self.kind}: {len(self.state)} devices.\n"
            f"\n"
            f"{includes}\n"
            f'#include "constants.h"\n'
            f'#include "core/time.h"\n'
            f'#include "core_s/StaticBlackboard.h"\n'
            f'#include "enums.h"\n'
            f'#include "services.h"\n'
            f"#include <cstdio>\n"
            f"#include <iterator>\n"
            f"\n"
            f"using namespace Constant;\n"
            f"\n"
            f"//The node's name, for whatever of its code asks, such as a board that says who it is.\n"
            f'extern const char node_name[] = "{self.name}";\n'
            f"\n"
            f"{self.body()}"
            f"{tasks}"
            f"\n"
            f"int main()\n"
            f"{{\n"
            f"\t//A line at a time, so what the node prints shows at once in a file or a pipe.\n"
            f"\tsetvbuf(stdout, nullptr, _IOLBF, 0);\n"
            f"\n"
            f"\tbool ok = true;\n"
            f"{inits}\n"
            f"\tif (!ok)\n"
            f"\t{{\n"
            f'\t\tprintf("{self.name}: init failed\\n");\n'
            f"\t\treturn 1;\n"
            f"\t}}\n"
            f"\n"
            f"\t//One pass is one cycle: each entry of the dispatch in the order the node's file lists them, then its tasks.\n"
            f"\twhile (true)\n"
            f"\t{{\n"
            f"{runs}\n"
            f"\t}}\n"
            f"}}\n"
        )


def main():
    parser = argparse.ArgumentParser(description="Turns a Control vehicle's YAML model into a program per node.")
    parser.add_argument("manifest", type=Path)
    parser.add_argument("out", type=Path)
    parser.add_argument("--namespace", default="demo", help="what Control builds the vehicle under, which names its shared memory")
    arguments = parser.parse_args()

    model = Model(arguments.manifest, arguments.namespace)
    nodes = [Node(model, entry["node"], entry["name"], model.kinds[entry["node"]], entry.get("overrides")) for entry in model.entries]
    by = f"//Generated from {model.manifest.name} by {Path(__file__).name}. Do not edit."

    arguments.out.mkdir(parents=True, exist_ok=True)
    for node in nodes:
        (arguments.out / f"{node.name}.cpp").write_text(node.code())

    # Each block's tokens, at its file's place in the model.
    for path in sorted(model.root.rglob("*_block.yaml")):
        target = arguments.out / path.relative_to(model.root).with_name(path.name.replace("_block.yaml", "_tokens.h"))
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text(model.tokens(path))

    constants = "".join(f"\tinline constexpr auto {name} = {cpp(value)};\n" for name, value in model.constants.items())
    (arguments.out / "constants.h").write_text(f"#pragma once\n\n{by}\n\nnamespace Constant\n{{\n{constants}}}\n")

    enums = []
    for name, members in model.enums.items():
        kind, machine, suffix = ENUM.match(name).groups()
        enums.append(f"namespace {kind}\n{{\n\tenum class {machine}_{suffix} : uint32_t\n\t{{\n" + ",\n".join(f"\t\t{member}" for member in members) + "\n\t};\n}\n")
    (arguments.out / "enums.h").write_text(f"#pragma once\n\n{by}\n\n#include <cstdint>\n\n" + "\n".join(enums))

    # A shared service is the name of its shared memory, as Control names it; any other is where its frames go.
    services = "".join(
        f'\tinline constexpr char {name}[] = "{model.namespace}.{name}";\n' if model.shared(name)
        else f'\tinline constexpr Udp::endpoint_t {name} = {{ "{service.get("address")}", {service.get("port")} }};\n'
        for name, service in model.services.items()
    )
    (arguments.out / "services.h").write_text(f'#pragma once\n\n{by}\n\n#include "core/Udp.h"\n\nnamespace Service\n{{\n{services}}}\n')

    def endpoint(service):
        found = model.services.get(service, {})
        return {"address": found.get("address"), "port": int(found.get("port", 0))}

    (arguments.out / "vehicle.json").write_text(json.dumps({
        "vehicle": model.vehicle,
        "nodes": {
            node.name: {
                "kind": node.kind,
                "commands": endpoint(node.command_service),
                "devices": {name: type_code for name, type_code, _ in node.state},
                "states": {name: model.enums[enum] for name, enum in node.declared.items()},
                "tasks": {task.name: {"devices": {name: type_code for name, type_code, _ in task.state}} for task in node.tasks},
            }
            for node in nodes
        },
        "frames": [frame for node in nodes for frame in node.frames],
    }, indent="\t") + "\n")

    (arguments.out / "report.txt").write_text("".join(f"{line}\n" for line in model.left_out))
    for node in nodes:
        tasks = "".join(f", task {task.name} {len(task.state)} devices" for task in node.tasks)
        print(f"{node.name}: {len(node.state)} devices, {len(node.frames)} frames sent{tasks}")
    print(f"left out: {len(model.left_out)} things, listed in {arguments.out / 'report.txt'}")


if __name__ == "__main__":
    main()
