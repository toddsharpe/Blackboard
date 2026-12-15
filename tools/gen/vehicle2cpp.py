#!/usr/bin/env python3
"""Turns a Control vehicle's YAML model, by its manifest, into a program per physical node, each on a StaticBlackboard.

    python3 tools/gen/vehicle2cpp.py src_demo/rocket_manifest.yaml build/demo/gen --namespace demo

Writes into the output directory, each file by the converter of the files it comes from:

    <node>.cpp        node2cpp.py   the node: its blackboard, then each entry of its dispatch as a class with init
                                    and dispatch
    <block>_tokens.h  block2h.py    a block's tokens, at its file's own place in the model: blocks/Pid_tokens.h for
                                    blocks/Pid_block.yaml. The block's header includes it in its class
    constants.h       const2h.py    the vehicle's constants, which the nodes' expressions are written in
    enums.h           sm2cpp.py     each state machine's states, commands and phases
    services.h        svc2h.py      where each service's frames go: a UDP endpoint, or the name of its shared memory
    vehicle.json      this file     each node's devices and each frame's layout, for command.py and listen.py
    report.txt        this file     what of the model has no equivalent here

The vehicle is what its files share: the nodes its manifest lists, its imports' constants and types, its services and
its machines' enums, and where each file of it is found. The converters ask it for those. They assemble and
translate: whether the model fits together is for the compiler to say. They refuse only what the compiler would pass,
or could not explain, each where node2cpp.py says.
"""

import argparse
import json
import re
from pathlib import Path

import block2h
import const2h
import sm2cpp
import svc2h
import task2cpp
from model import ARRAY, ENUM, NAME, load
from node2cpp import Node


class Vehicle:
    """A vehicle's model: what its manifest, imports and services say, and each kind of node it has."""

    def __init__(self, manifest, namespace):
        self.manifest = manifest
        self.namespace = namespace
        self.root = manifest.parent
        data = load(manifest)
        self.name = data["vehicle"]
        self.entries = data["nodes"]
        self.left_out = []

        self.constants = {}
        self.constant_files = []
        self.types = {}
        for path in sorted((self.root / "imports").glob("*.yaml")):
            imported = load(path)
            if "constants" in imported:
                self.constant_files.append(path)
            self.constants.update(imported.get("constants", {}))
            self.types.update(imported.get("types", {}))

        self.services_file = self.root / "svc" / "services_svc.yaml"
        self.services = {service["name"]: service for service in load(self.services_file)["services"]}

        # Each kind of node, and the enums of each of its machines. A task's machines are the task's own.
        self.kinds = {}
        self.enums = {}
        for kind in dict.fromkeys(entry["node"] for entry in self.entries):
            node = load(self.root / "nodes" / kind / f"{kind}_node.yaml")
            self.kinds[kind] = node
            dispatches = [(kind, node["dispatch"])] + [(task, task2cpp.read(self, kind, task)["dispatch"]) for task in node.get("tasks", [])]
            for owner, dispatch in dispatches:
                for item in dispatch:
                    if "machine" in item:
                        self.enums.update(sm2cpp.enums(owner, item["machine"], sm2cpp.read(self, kind, item["machine"])))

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
        """An expression with each constant of the vehicle named in full, for where a name of its own would hide it: a
        block's param is often bound to the constant of the same name."""
        return re.sub(r"(?<![\w.:])[A-Za-z_]\w*", lambda found: f"Constant::{found.group(0)}" if found.group(0) in self.constants else found.group(0), text)

    def is_value(self, text):
        """Whether what an input is bound to is a value and not a device: a constant, true or false, or anything that
        isn't written as a name, which is a number or an expression of them."""
        return isinstance(text, str) and (text.strip() in self.constants or text.strip() in ("true", "false") or not NAME.match(text.strip()))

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


def main():
    parser = argparse.ArgumentParser(description="Turns a Control vehicle's YAML model into a program per node.")
    parser.add_argument("manifest", type=Path)
    parser.add_argument("out", type=Path)
    parser.add_argument("--namespace", default="demo", help="what Control builds the vehicle under, which names its shared memory")
    arguments = parser.parse_args()

    vehicle = Vehicle(arguments.manifest, arguments.namespace)
    nodes = [Node(vehicle, entry["node"], entry["name"], vehicle.kinds[entry["node"]], entry.get("overrides")) for entry in vehicle.entries]

    arguments.out.mkdir(parents=True, exist_ok=True)
    for node in nodes:
        (arguments.out / f"{node.name}.cpp").write_text(node.code())

    # Each block's tokens, at its file's place in the model.
    for path in sorted(vehicle.root.rglob("*_block.yaml")):
        target = arguments.out / path.relative_to(vehicle.root).with_name(block2h.target(path))
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text(block2h.tokens(vehicle, path))

    (arguments.out / "constants.h").write_text(const2h.header(vehicle))
    (arguments.out / "enums.h").write_text(sm2cpp.header(vehicle))
    (arguments.out / "services.h").write_text(svc2h.header(vehicle))

    def endpoint(service):
        found = vehicle.services.get(service, {})
        return {"address": found.get("address"), "port": int(found.get("port", 0))}

    (arguments.out / "vehicle.json").write_text(json.dumps({
        "vehicle": vehicle.name,
        "nodes": {
            node.name: {
                "kind": node.kind,
                "commands": endpoint(node.command_service),
                "devices": {name: type_code for name, type_code, _ in node.state},
                "states": {name: vehicle.enums[enum] for name, enum in node.declared.items()},
                "tasks": {task.name: {"devices": {name: type_code for name, type_code, _ in task.state}} for task in node.tasks},
            }
            for node in nodes
        },
        "frames": [frame for node in nodes for frame in node.frames],
    }, indent="\t") + "\n")

    (arguments.out / "report.txt").write_text("".join(f"{line}\n" for line in vehicle.left_out))
    for node in nodes:
        tasks = "".join(f", task {task.name} {len(task.state)} devices" for task in node.tasks)
        print(f"{node.name}: {len(node.state)} devices, {len(node.frames)} frames sent{tasks}")
    print(f"left out: {len(vehicle.left_out)} things, listed in {arguments.out / 'report.txt'}")


if __name__ == "__main__":
    main()
