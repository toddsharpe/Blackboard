"""Turns a telemetry's file, <telemetry>_telem.yaml, into a node's sender of it.

A telemetry is a frame like a share's, sent to whoever listens on its service and not to one node: the same header,
the same schema, the devices end to end. It puts nothing on the node's blackboard; it must find there what it names.
"""

from model import identifier, load
from share2cpp import sender


def telemetry(node, name):
    """The entry of a node's dispatch that sends a telemetry."""
    file = load(node.vehicle.find(node.kind, "telem", f"{name}_telem.yaml"))
    devices = [pair for device in file["devices"] for pair in node.vehicle.expand(device["name"], device["type"])]
    sender(node, f"telem_{identifier(name)}", f"telemetry: {name}", file, devices, file["service"], name, "telemetry")
