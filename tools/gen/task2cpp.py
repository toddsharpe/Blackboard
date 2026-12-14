"""Turns a node's task, <task>_task.yaml, into its part of the node's program.

A task is a second dispatch that belongs to a node, with a blackboard of its own. Its file is read as a node's is, by
node2cpp.py. Its code goes into its node's program, in a namespace of its name, with an init and a dispatch the node's
main calls: it runs once after each of the node's cycles. It and its node exchange devices only through shares, which
keep their names unchanged.
"""

from model import identifier, load


def read(vehicle, kind, name):
    """A task's file, which a node of this kind names."""
    return load(vehicle.root / "nodes" / kind / "task" / f"{name}_task.yaml")


def code(task):
    """A task: its blackboard and its entries in a namespace of its name, with an init and a dispatch for its node's
    program to call."""
    inits = "\n".join(f"\tok = ok && {init};" for init in task.inits)
    runs = "\n".join("\t" + line for run in task.runs for line in run.split("\n"))
    text = (
        f"{task.body()}"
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
        f"//task: {task.name}, of {task.parent.name}. {len(task.state)} devices on a blackboard of its own. It runs once after each of the\n"
        f"//node's cycles, and exchanges devices with the node only through shares.\n"
        f"namespace {identifier(task.name)}\n{{\n{indented}\n}}\n"
    )
