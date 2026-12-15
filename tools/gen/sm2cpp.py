"""Turns a state machine's file, <machine>_sm.yaml, into its enums and its tables.

The enums are the machine's states, commands and phases, numbered as Control numbers them, in a namespace of whose
the machine is, the kind of node that runs it or the task: enums.h holds every machine's. The tables are the machine's
triggers, transitions and steps, with the class that runs them, in the node's program. States, commands and phases are
written there by name, for the compiler to find in the enums.

A machine's own devices go on the node's blackboard: where it is, its command buffer, its phase flags and its outputs.
An output is a value an operator may override on a node that takes commands: see node2cpp.py. A block a phase names
runs only while that phase's flag is true.

A machine's values take the type of the device they meet, which a later entry of the dispatch may write. So a node
makes a machine's code once every entry's devices are gathered.
"""

from pathlib import Path

from model import CONDITION, ENUM, OPS, cpp, load


def read(vehicle, kind, name):
    """A machine's file: the node's own when it has one, the vehicle's otherwise."""
    return load(vehicle.find(kind, "sm", f"{name}_sm.yaml"))


def enums(owner, name, file):
    """A machine's enums, each by its name in the model: its states, its commands and, when it has phases, those.
    The owner is whose machine it is: a kind of node, or a task."""
    states = file.get("states", [])
    found = {f"{owner}.{name}_State": [state["name"] for state in states]}

    # Commands: none, then each trigger's, then each timeout's, in the order the states' transitions first name them.
    # A timeout no state moves on comes last. A command nothing raises is no member, so a transition on one does not
    # compile.
    triggered = [trigger["command"] for trigger in file.get("triggers", [])]
    timeouts = [step["timeout"] for state in states for step in state.get("sequence", []) if "timeout" in step]
    moved_on = [command for state in states for command in state.get("transitions") or {} if command in timeouts]
    found[f"{owner}.{name}_Command"] = list(dict.fromkeys(["NoCmd"] + triggered + moved_on + timeouts))

    # Phases: none, then each the machine has, in the order its states are first in them. One no state is in comes last.
    if "phases" in file:
        entered = [state["phase"] for state in states if state.get("phase") in file["phases"]]
        found[f"{owner}.{name}_Phase"] = list(dict.fromkeys(["None"] + entered + list(file["phases"])))
    return found


def header(vehicle):
    """enums.h: the enums of every machine of every kind of node."""
    declared = []
    for name, members in vehicle.enums.items():
        owner, machine, suffix = ENUM.match(name).groups()
        declared.append(f"namespace {owner}\n{{\n\tenum class {machine}_{suffix} : uint32_t\n\t{{\n" + ",\n".join(f"\t\t{member}" for member in members) + "\n\t};\n}\n")
    return f"#pragma once\n\n//Generated from each node's state machines by {Path(__file__).name}. Do not edit.\n\n#include <cstdint>\n\n" + "\n".join(declared)


def gates(vehicle, kind, name):
    """The blocks a machine's phases name, each with the flag that is true while it is to run."""
    file = read(vehicle, kind, name)
    return {block: f"{name}.enabled.{block}" for names in file.get("phases", {}).values() for block in names}


def devices(node, name):
    """Puts a machine's own devices on the blackboard: where it is, its command buffer, its phase flags and its
    outputs."""
    file = read(node.vehicle, node.kind, name)
    node.add(f"{name}.current_state", f"{node.owner}.{name}_State")
    node.add(f"{name}.previous_state", f"{node.owner}.{name}_State")
    node.add(f"{name}.pending", f"{node.owner}.{name}_Command")
    node.add(f"{name}.tick", "u32")
    node.add(f"{name}.state_entry_time", "i64")
    if "phases" in file:
        node.add(f"{name}.current_phase", f"{node.owner}.{name}_Phase")
        for names in file["phases"].values():
            for enabled in names:
                node.add(f"{name}.enabled.{enabled}", "bool")
    for output in file.get("outputs", []):
        node.add_value(f"{name}.{output['name']}", output["type"])


def machine(node, name, written):
    """A machine's tables and the class that runs them, as the object, init and run code of its entry, with the Mux
    of each output it writes."""
    file = read(node.vehicle, node.kind, name)
    enum = f"{node.owner}::{name}"

    triggers = []
    for trigger in file.get("triggers", []):
        tests = []
        for text in trigger.get("when_all") or trigger.get("when_1") or []:
            found = CONDITION.match(str(text).strip())
            if not found:
                tests.append(cpp(text))
                continue
            left, op, right = (part.strip() for part in found.groups())
            value = f'b.get<"{right}">()' if node.is_device(right) else node.typed(right, left)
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
            targets = [(node.written_as.get(f"{name}.{output}", f"{name}.{output}"), value) for output, value in step.get("set", {}).items()]
            sets = "".join(f' b.set<"{target}">({node.typed(value, target)});' for target, value in targets)
            timeout = f"uint32_t({enum}_Command::{step['timeout']})" if "timeout" in step else "0"
            steps.append(f"\t{{ {here}, {tick}, " + (f"[](State& b) {{{sets} }}" if sets else "nullptr") + f", {timeout} }},")

    # The phase devices: which phase each state is in, and each flag true in the phases that name it. A state the
    # machine doesn't have is in no phase.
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
            f"\t\tconst uint32_t phase = state < std::size({name}_phases) ? {name}_phases[state] : uint32_t({enum}_Phase::None);\n"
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
    names = ", ".join(f'"{state}"' for state in node.vehicle.enums[f"{node.owner}.{name}_State"])
    node.includes.update(["core_s/StaticStateMachine.h", "core_s/StaticWatch.h"])
    objects = (
        f"//machine: {name}\n"
        f"{trigger_table}{transition_table}{step_table}{tables}"
        f"static constexpr static_machine_t<State> {name}_machine =\n{{\n"
        f"\t{trigger_use},\n\t{transition_use},\n\t{step_use},\n\t{phase}\n}};\n"
        f"static constexpr const char* {name}_states[] = {{ {names} }};\n"
        f'static StaticStateMachine<State, "{name}.current_state", "{name}.previous_state", "{name}.pending", "{name}.tick", "{name}.state_entry_time"> machine_{name};\n'
        f'static StaticStateWatch<State, "{name}.current_state"> watch_{name};'
    )
    init = f'machine_{name}.init(state, {name}_machine) && watch_{name}.init(state, "{node.name}", "{name}", {name}_states, std::size({name}_states))'
    mux_objects, mux_inits, mux_runs = node.muxes(written)
    return "\n\n".join([objects] + mux_objects), " && ".join([init] + mux_inits), "\n".join([f"machine_{name}.dispatch(time);", f"watch_{name}.dispatch(time);"] + mux_runs)
