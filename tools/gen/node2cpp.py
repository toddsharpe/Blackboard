"""Turns a node, <kind>_node.yaml as the vehicle's manifest names it, into the node's program: <node>.cpp.

A node is its blackboard, then each entry of its dispatch as a class with init and dispatch, in the order its file
lists them. Each kind of entry is turned into code by the converter of the file it names:

    block      this file, with the block's tokens from block2h.py
    commands   commands2cpp.py
    share_rx   share2cpp.py
    share_tx   share2cpp.py
    telemetry  telem2cpp.py
    alarms     alarms2cpp.py
    machine    sm2cpp.py

and a task of the node by task2cpp.py.

It assembles and translates. It gathers the devices the node's entries write, which become the node's blackboard, and
writes each entry as a template instantiated with the names, types and values the model's files give. Whether those
fit together is for the compiler to say: every class a node is built from refuses a device that isn't on the
blackboard or isn't the type it is used as.

It refuses only what the compiler would pass, or could not explain: a device two entries write, which would be
whichever wrote last; a manifest's override that names no block of the node, which would change nothing; and a Cycle
block in a task, which has no cycle of its own.

What goes on a node's blackboard: what its blocks write, the commands it takes, the shares it receives with their
receipts, its alarms and its machines. A share it sends, a telemetry, a gate and a block's input put nothing there;
they must find what they name. A device that is an array is one key of the blackboard, its values side by side. Each
value is still a device of its own, named by the array's name and its index, and it is by those names that shares,
telemetry and commands reach them.

A block is run when a header of its name sits beside its file, Fresh.h beside Fresh_block.yaml: a class template that
takes the blackboard and four structs, its params, inputs, outputs and state. Each entry that runs the block fills
the four in from its params and binds. An input's port is to a const value, so a block can read through it and not
write. An input bound to a constant, to true or false, or to anything that isn't written as a name, a number or an
expression such as -GimbalLimit, is no device at all: it reads as that value.
The header is included by its path from the folder that holds the vehicle's folder. A block's file is in the node's
blocks folder or the vehicle's, or in any folder under one of them. A block written for any type names the type by a
letter, and each entry gives the letter a type.

On a node that takes commands, an operator may override each scalar a block writes, each output of a machine and
each value an alarm compares against. Such a value X is four devices: X_ctrl, which its writer writes, X_operator
and X_override, which commands set, and X, which every reader sees. The model's Mux block joins them, run right
after the writer: X is X_operator while X_override is true, and X_ctrl otherwise.
"""

import sys
from pathlib import Path

import commands2cpp
import sm2cpp
import task2cpp
from alarms2cpp import alarms
from model import ARRAY, DEVICE, TYPES, cpp, identifier, key, literal, load
from share2cpp import share_rx, share_tx
from telem2cpp import telemetry


class Node:
    """One physical node, or one task of a node: the devices on its blackboard, and the code of each entry of its
    dispatch."""

    def __init__(self, vehicle, kind, name, file, overrides=None, parent=None):
        self.vehicle = vehicle
        self.kind = kind
        self.name = name
        self.file = file
        self.overrides = overrides or {}
        self.parent = parent  # the node a task belongs to
        self.owner = name if parent else kind  # whose its machines' enums are: a task's are its own
        self.tasks = [] if parent else [Node(vehicle, kind, task, task2cpp.read(vehicle, kind, task), parent=self) for task in file.get("tasks", [])]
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
        self.shares = {}    # service -> the share that goes through it
        self.written_as = {}  # a value an operator may override -> the device its writer writes
        self.pending = []     # the values written since the last entry's Muxes were made
        self.writers = {}     # name -> the entry that writes it
        self.writing = None   # the entry whose devices are being gathered: its place in the dispatch and its title

        # A block a machine's phase names runs only while that phase's flag is true.
        self.gated = {}
        for item in self.file["dispatch"]:
            if "machine" in item:
                self.gated.update(sm2cpp.gates(vehicle, self.kind, item["machine"]))

        # An alarm's values and a machine's take the type of the device they meet, which a later entry may write, and
        # the commands are told every device that holds an enum. So their code waits until every entry's devices are
        # gathered: the alarms' first, as a machine may read them, and the commands' last.
        later = []
        for place, item in enumerate(self.file["dispatch"]):
            self.writing = (place, self.title(item))
            if "alarms" in item or "machine" in item or "commands" in item:
                if "machine" in item:
                    sm2cpp.devices(self, item["machine"])
                if "commands" in item:
                    commands2cpp.devices(self, item["commands"])
                later.append((len(self.runs), len(self.objects), len(self.inits), place, item, self.take()))
            else:
                self.entry(item)

        code = {}
        converters = {
            "alarms": lambda name, written: alarms(self, name),
            "machine": lambda name, written: sm2cpp.machine(self, name, written),
            "commands": lambda name, written: commands2cpp.commands(self, name),
        }
        for kind, convert in converters.items():
            for index, (_, _, _, place, item, written) in enumerate(later):
                if kind in item:
                    self.writing = (place, self.title(item))
                    code[index] = convert(item[kind], written)
        for index in reversed(range(len(later))):
            run, obj, init, _, _, _ = later[index]
            self.objects.insert(obj, code[index][0])
            self.inits.insert(init, code[index][1])
            self.runs.insert(run, code[index][2])

        # An override that names nothing of the node would change nothing and say nothing. An alarms file's name is
        # let by, as a Control manifest may name one: see docs/Alarms.md.
        named = {item.get("name", item.get("block")) for item in self.file["dispatch"] if "block" in item}
        named |= {item["alarms"] for item in self.file["dispatch"] if "alarms" in item}
        in_tasks = {item.get("name", item.get("block")) for task in self.tasks for item in task.file["dispatch"] if "block" in item}
        for override in self.overrides:
            if override in named:
                continue
            if override in in_tasks:
                sys.exit(f"{self.name}: the manifest overrides {override}, a block of a task: a manifest reaches only a node's own blocks")
            sys.exit(f"{self.name}: the manifest overrides {override}, and a {self.kind} has no block of that name")

    @staticmethod
    def title(item):
        """What an entry of the dispatch is called where it is named to whoever wrote the model."""
        if "block" in item:
            return f"block {item.get('name', item['block'])}"
        if "share_rx" in item:
            return f"share_rx {item['share_rx'].get('share')} from {item['share_rx'].get('node')}"
        for kind in ("commands", "alarms", "machine"):
            if kind in item:
                return f"{kind} {item[kind]}"
        return str(item)

    def leave_out(self, text):
        self.vehicle.left_out.append(f"{self.name}: {text}")

    def add(self, name, type_text, value=None, shared=False):
        """Puts a device on the blackboard, or an array of them, for the entry that writes it. Returns each device's
        name and type code. One entry writes a device, but for a count that several add to, which is shared."""
        enum = type_text.strip()
        while enum in self.vehicle.types:
            enum = self.vehicle.types[enum]
        expanded = self.vehicle.expand(name, type_text)

        # An array is one key of the blackboard, its values side by side, and a device for each of them.
        if expanded:
            entry = (name, expanded[0][1], value, None if len(expanded) == 1 else len(expanded))
            if (entry[0], entry[1], entry[3]) not in [(known[0], known[1], known[3]) for known in self.board]:
                self.board.append(entry)
        for device, type_code in expanded:
            first = self.writers.setdefault(device, self.writing)
            if first[0] != self.writing[0] and not shared:
                sys.exit(f"{self.name}: {device} is written by {first[1]} and by {self.writing[1]}")
            if (device, type_code) not in [(known, code) for known, code, _ in self.state]:
                self.state.append((device, type_code, value))
            self.types.setdefault(device, type_code)
            if enum in self.vehicle.enums:
                self.declared[device] = enum
        return expanded

    def add_value(self, name, type_text, value=None):
        """Puts on the blackboard a value an operator may override: what every reader sees, what was computed, the
        operator's value, and whether the operator's is used. Returns the device its writer writes, with its type
        code: what was computed. An array, or a value on a node that takes no commands, is one plain device."""
        expanded = self.vehicle.expand(name, type_text)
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
            header = self.vehicle.find_block(self.kind, "Mux").with_name("Mux.h")
            self.includes.add(header.resolve().relative_to(self.vehicle.root.resolve().parent).as_posix())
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
        if text in self.vehicle.enums.get(enum, []):
            return f"static_cast<uint32_t>({enum.replace('.', '::')}::{text})"
        return cpp(text)

    def typed(self, text, device):
        """A value written out as the type of the device it is compared with or set to, when that device is known."""
        written = self.expression(text, device)
        return literal(written, self.types[device]) if device in self.types else written

    def entry(self, item):
        """One entry of the dispatch, by the converter of the file it names. Alarms, machines and commands come
        later."""
        if "block" in item:
            self.block(item)
        elif "share_rx" in item:
            share_rx(self, item["share_rx"])
        elif "share_tx" in item:
            share_tx(self, item["share_tx"])
        elif "telemetry" in item:
            telemetry(self, item["telemetry"])
        else:
            sys.exit(f"{self.name}: can't read the dispatch entry {item}")

    def block(self, item):
        """The entry of the dispatch that runs a block: the block's four structs, filled in from the entry's params
        and binds, and the block's class made of them."""
        block = item["block"]
        instance = item.get("name", block)
        if block == "Cycle" and self.parent:
            sys.exit(f"{self.parent.name}: task {self.name} has a Cycle block, and a task has no cycle of its own: its node runs it, and gives each pass its time")
        bind = {**item.get("bind", {}), **self.overrides.get(instance, {})}
        path = self.vehicle.find_block(self.kind, block)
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
                type_code, _ = self.vehicle.resolve(type_of(param))
                params.append(f"\tstatic constexpr {TYPES.get(type_code, type_code)} {identifier(param['name'])} = {literal(self.vehicle.qualify(cpp(text)), type_code)};")

        def ports(listed, kind):
            lines = []
            for port in listed:
                # An input or output is a device by the port's own name unless the entry binds it to another. A block's
                # state is a device of its own, under the instance's name. The block writes its outputs and its state,
                # which puts them on the blackboard; its inputs it must find there.
                bound = f"{instance}.{port['name']}" if kind == "state" else bind.get(port["name"], port["name"])
                type_text = type_of(port)
                type_code, count = self.vehicle.resolve(type_text)
                cpp_type = TYPES.get(type_code, type_code)
                member = identifier(port["name"])

                # An input's port is to a const value, so the block can read through it and not write.
                held = f"const {cpp_type}" if kind == "input" else cpp_type
                if count is None:
                    # A list is an array of however many devices the entry binds.
                    names = bound if isinstance(bound, list) else [bound]
                    lines.append(f"\tstatic constexpr static_ports_t<{held}" + "".join(f', "{name}"' for name in names) + f"> {member} = {{}};")
                    continue
                if kind == "input" and count == 1 and self.vehicle.is_value(bound):
                    # An input the entry gives a value, not a device, reads as that value.
                    lines.append(f"\tstatic constexpr static_constant_t<{cpp_type}> {member} = {{ {literal(self.vehicle.qualify(cpp(bound)), type_code)} }};")
                    continue
                if kind == "input":
                    devices = self.vehicle.expand(bound, type_text)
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
        self.includes.add(header.resolve().relative_to(self.vehicle.root.resolve().parent).as_posix())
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

    @staticmethod
    def passes(task):
        """A task's part of its node's cycle, written into the node's main: nothing but that loop says when a task runs."""
        return (
            f"\t\t//{task} runs on its own period: a pass at each multiple of it that falls in this cycle, with that time.\n"
            f"\t\tfor (nano_t pass = (time + {task}::period - 1) / {task}::period * {task}::period; pass < time + period; pass += {task}::period)\n"
            f"\t\t\t{task}::dispatch(pass);"
        )

    def code(self):
        """The node's program."""
        includes = "\n".join(f'#include "{include}"' for include in sorted(self.includes.union(*(task.includes for task in self.tasks))))
        tasks = "".join(f"\n{task2cpp.code(task)}" for task in self.tasks)
        inits = "\n".join([f"\tok = ok && {init};" for init in self.inits] + [f"\tok = ok && {identifier(task.name)}::init();" for task in self.tasks])
        runs = "\n".join(["\t\t" + line for run in self.runs for line in run.split("\n")] + [self.passes(identifier(task.name)) for task in self.tasks])
        return (
            f"//Generated from {self.kind}_node.yaml by {Path(__file__).name}. Do not edit.\n"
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
