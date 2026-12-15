"""Turns a node's alarms file into the node's alarms.

An alarm's devices go on the node's blackboard: whether it is raised, whether it is inhibited, and each condition's
count. A value an alarm compares against is one an operator may override on a node that takes commands, so it is a
device too, with the Mux that joins what was computed to the operator's value: see node2cpp.py.

An alarm's values take the type of the device they are compared with, which a later entry of the dispatch may write.
So a node makes its alarms' code once every entry's devices are gathered.
"""

from model import cpp, identifier, load


def value_name(alarm, index, side):
    """The device on one side of a condition: the one written there, or the one holding the value written there."""
    condition = alarm["conditions"][index]
    return f"alarm.{alarm['name']}_{index + 1}_value{side + 1}" if condition["literals"][side] else condition["values"][side]


def count_name(alarm, index):
    return f"alarm.{alarm['name']}_{index + 1}_count"


def alarm_devices(alarms, types):
    """The devices the alarms add to the blackboard: each a name, a type code and a first value, or None.

    types gives the type code of each device already on the blackboard. A value takes the type of the device it is
    compared with. Nothing is checked here: StaticAlarms and the blackboard refuse what doesn't fit when it compiles.
    """
    devices = []
    for alarm in alarms:
        devices.append((f"alarm.{alarm['name']}", "bool", None))
        devices.append((f"alarm.{alarm['name']}_inhibit", "bool", None))
        devices.append((f"alarm.{alarm['name']}_alarmed", "bool", None))

        for index, condition in enumerate(alarm["conditions"]):
            texts, literals = condition["values"], condition["literals"]

            # The device a value is compared with gives it its type. With no device to go by, the value's own look.
            known = [types[text] for text, literal in zip(texts, literals) if not literal and text in types]
            for side, text in enumerate(texts):
                if literals[side]:
                    looks = "bool" if text in ("true", "false") else "i64" if text.lstrip("+-").isdigit() else "f64"
                    devices.append((value_name(alarm, index, side), known[0] if known else looks, text))

            if str(condition["persistence"]) != "1":
                devices.append((count_name(alarm, index), "u32", None))

    return devices


def alarm_arguments(alarms):
    """The static_alarm_t of each alarm, as StaticAlarms' template arguments."""
    arguments = []
    for alarm in alarms:
        conditions = []
        for index, condition in enumerate(alarm["conditions"]):
            parts = [f'"{value_name(alarm, index, 0)}"', f"AlarmOp::{condition['op']}", f'"{value_name(alarm, index, 1)}"']
            if str(condition["persistence"]) != "1":
                parts += [cpp(condition["persistence"]), f'"{count_name(alarm, index)}"']
            conditions.append(f"\t\tstatic_condition_t<{', '.join(parts)}>")

        name = f"alarm.{alarm['name']}"
        arguments.append(",\n".join([f'\tstatic_alarm_t<"{name}", "{name}_inhibit", "{name}_alarmed", AlarmWhen::{alarm["when"]}'] + conditions) + ">")

    return arguments


def alarms(node, name):
    """The alarms of one entry of a node's dispatch, as its object, init and run code. Puts the alarms' devices on
    the blackboard."""
    listed = []
    for alarm in load(node.vehicle.find(node.kind, "alarms", f"{name}.yaml")).get("alarms", []):
        conditions = []
        for condition in alarm.get("when_all") or alarm.get("when_1") or []:
            texts = [str(condition["value1"]).strip(), str(condition["value2"]).strip()]
            literals = tuple(not node.is_device(text) for text in texts)
            values = tuple(node.expression(text, texts[1 - side]) if literals[side] else text for side, text in enumerate(texts))
            conditions.append({"values": values, "literals": literals, "op": condition["op"], "persistence": condition["persistence"]})
        listed.append({"name": alarm["name"], "when": "all" if "when_all" in alarm else "one", "conditions": conditions})

    # A value an alarm compares against is one an operator may override. Its first value is what was computed.
    for device, type_code, value in alarm_devices(listed, node.types):
        if value is None:
            node.add(device, type_code)
        else:
            node.add_value(device, type_code, value)
    mux_objects, mux_inits, mux_runs = node.muxes(node.take())

    # Named for the file, as a node may list more than one.
    variable = f"alarms_{identifier(name)}"
    watched = "".join(f', "alarm.{alarm["name"]}"' for alarm in listed)
    node.includes.update(["core_s/StaticAlarms.h", "core_s/StaticWatch.h"])
    objects = f"//alarms: {name}\nstatic StaticAlarms<" + ",\n".join(["State"] + alarm_arguments(listed)) + f"> {variable};\nstatic StaticWatch<State{watched}> watch_{variable};"
    init = f'{variable}.init(state) && watch_{variable}.init(state, "{node.name}")'
    return "\n\n".join([objects] + mux_objects), " && ".join([init] + mux_inits), "\n".join([f"{variable}.dispatch(time);", f"watch_{variable}.dispatch(time);"] + mux_runs)
