"""Turns a node's commands file into the node's command receiver.

Each command the file lists is a device the node takes from an operator, so each goes on the node's blackboard, with
the counts of the commands that were taken and refused. A node that takes commands is one whose values an operator may
override: see node2cpp.py.

A command reaches any device of the node by the hash of its name, and a device that holds an enum is a u32, which would
take any number. So the receiver is given each enum device with how many values it has, and refuses any other. Which
devices those are is known once every entry's devices are gathered, so a node makes its receiver's code then.
"""

from model import load


def devices(node, name):
    """Puts the devices of a node's commands on the blackboard, with the counts of what was taken and refused."""
    file = load(node.vehicle.find(node.kind, "commands", f"{name}.yaml"))
    for command in file.get("commands", []):
        node.add(command["name"], command["type"])
    node.add("rx.commands.valid", "u32")
    node.add("rx.commands.invalid", "u32")
    node.add("rx.rejected", "u32", shared=True)
    node.command_service = file["service"]


def commands(node, name):
    """The entry of a node's dispatch that takes its commands, as its object, init and run code."""
    limits = [f'\t{{ blackboard_id("{device}"), {len(node.vehicle.enums[enum])} }},' for device, enum in node.declared.items()]
    table = ""
    given = ""
    if limits:
        table = "\n//Each enum device, with how many values it has.\nstatic constexpr static_limit_t command_limits[] =\n{\n" + "\n".join(limits) + "\n};"
        given = ", command_limits, std::size(command_limits)"

    node.includes.add("core_s/StaticCmdReceiver.h")
    objects = f'//commands: {name}\nstatic StaticCmdReceiver<State, "rx.commands.valid", "rx.commands.invalid", "rx.rejected"> commands;{table}'
    return objects, f'commands.init(state, Service::{node.command_service}, "{node.name}"{given})', "commands.dispatch(time);"
