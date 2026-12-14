"""Turns a node's commands file into the node's command receiver.

Each command the file lists is a device the node takes from an operator, so each goes on the node's blackboard, with
the counts of the commands that were taken and refused. A node that takes commands is one whose values an operator may
override: see node2cpp.py.
"""

from model import load


def commands(node, name):
    """The entry of a node's dispatch that takes its commands."""
    file = load(node.vehicle.find(node.kind, "commands", f"{name}.yaml"))
    for command in file.get("commands", []):
        node.add(command["name"], command["type"])
    node.add("rx.commands.valid", "u32")
    node.add("rx.commands.invalid", "u32")
    node.add("rx.rejected", "u32")

    node.command_service = file["service"]
    node.includes.add("core_s/StaticCmdReceiver.h")
    node.objects.append(f'//commands: {name}\nstatic StaticCmdReceiver<State, "rx.commands.valid", "rx.commands.invalid", "rx.rejected"> commands;')
    node.inits.append(f'commands.init(state, Service::{file["service"]}, "{node.name}")')
    node.runs.append("commands.dispatch(time);")
