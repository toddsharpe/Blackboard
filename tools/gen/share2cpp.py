"""Turns a share's file, <share>_share.yaml, into a node's sender or receiver of it.

A share is the devices one node sends another. The node that receives it writes them, so they go on its blackboard,
another node's under that node's name, with the receipt that says how the share is arriving. The node that sends it
puts nothing on its blackboard: it must find there what the share names.

Both ends carry the share's spec, which marks a frame as this share's: the sender's name and the schema Control writes
for the share's devices, its hash in every frame and its text a fragment at a time.

Both ends work once in the share's period, whatever the cycles of their nodes: the sender at the share's phase, the
receiver at the period's start. The receiver reads two frames at most, so a service carries one share.

A node and its task exchange devices only through shares, which keep their names unchanged.
"""

import hashlib
import sys
import zlib

from model import ARRAY, TYPE_SIZES, cpp, identifier, load


def share(node, name):
    """A share's file, and what its link adds to the name of the service it goes through."""
    file = load(node.vehicle.find(node.kind, "share", f"{name}_share.yaml"))
    link = f"_{file['link']}" if "link" in file else ""
    return file, link


def alone(node, service, name):
    """Notes the share that goes through a service, which carries no other: a receiver reads two frames a period, its
    share's and one more for the two ends' clocks, and another share's frames would be among them."""
    if service in node.shares:
        sys.exit(f"{node.name}: {node.shares[service]} and {name} both go through {service}, and a service carries one share: name a link in one of them")
    node.shares[service] = name


def schema(vehicle, devices):
    """A frame's schema as Control writes it: each alias and enum its devices use, then each device's type and name."""
    declarations = []

    def declare(text):
        array = ARRAY.match(text)
        text = array.group(1) if array else text
        if text in vehicle.types:
            declare(vehicle.types[text])
            declaration = f"t:{vehicle.types[text]}:{text}"
        elif text in vehicle.enums:
            declaration = f"e:[{'|'.join(vehicle.enums[text])}]:{text}"
        else:
            return
        if declaration not in declarations:
            declarations.append(declaration)

    for device in devices:
        if vehicle.resolve(device["type"]) != ("bool", 1):
            declare(device["type"].strip())
    return ";".join(declarations + [f"{device['type'].strip()}:{device['name']}" for device in devices])


def spec(node, sender, name, file):
    """Declares a frame's spec, what marks a frame as this one, and returns its name with the frame's facts."""
    if file.get("pack_bools") == "true":
        sys.exit(f"{node.name}: {name} packs its bools eight to a byte, which can't be written here")

    text = schema(node.vehicle, file["devices"])
    digest = hashlib.md5(text.encode("ascii")).digest()

    # Raw DEFLATE, padded to whole fragments of 16 bytes: a frame carries one, the next frame the next.
    deflate = zlib.compressobj(9, zlib.DEFLATED, -15)
    stream = deflate.compress(text.encode("ascii")) + deflate.flush()
    stream += bytes(-len(stream) % 16)
    size = 52 + sum(TYPE_SIZES.get(type_code, 0) for device in file["devices"] for _, type_code in node.vehicle.expand(device["name"], device["type"]))

    variable = f"{identifier(sender)}_{identifier(name)}"
    facts = {"schema": text, "hash": digest.hex(), "size": size, "fragments": len(stream) // 16, "stream": stream.hex()}
    if variable in node.specs:
        return f"spec_{variable}", facts

    # Declared once, though the node may send the frame to several others.
    node.specs.add(variable)
    rows = [", ".join(f"0x{byte:02x}" for byte in stream[row:row + 16]) for row in range(0, len(stream), 16)]
    node.objects.append(
        f"//{name} from {sender}: {size} bytes, {text}\n"
        f"static constexpr uint8_t schema_{variable}[] =\n{{\n" + "".join(f"\t{row},\n" for row in rows) + "};\n"
        f'static constexpr share_spec_t spec_{variable} = {{ "{sender}", {{ {", ".join(f"0x{byte:02x}" for byte in digest)} }}, schema_{variable}, {len(stream) // 16} }};'
    )
    return f"spec_{variable}", facts


def share_rx(node, item):
    """The entry of a node's dispatch that receives a share."""
    name = item["share"]
    file, link = share(node, name)

    # Who sends it: a task's node, a node's task, or another node. A node and its task share names unchanged;
    # another node's fields take its name in front.
    if node.parent:
        sender, prefix = node.parent.name, ""
    elif item["node"] in [task.name for task in node.tasks]:
        sender, prefix = item["node"], ""
    else:
        sender, prefix = item["node"], f"{item['node']}."

    # What it receives is its to write, so each goes on the blackboard, with the receipt and the node's count of the
    # frames that weren't what they were taken for.
    devices = []
    for device in file["devices"]:
        devices += node.add(prefix + device["name"], device["type"])
    service = f"{sender}_to_{node.name}{link}"
    alone(node, service, name)
    receipt =[f"rx.{sender}.{name}.{field}" for field in ("count", "time", "stamp", "connected")]
    node.add(receipt[0], "u32")
    node.add(receipt[1], "i64")
    node.add(receipt[2], "i64")
    node.add(receipt[3], "bool")
    receipt.append("rx.rejected")
    node.add("rx.rejected", "u32", shared=True)

    named, _ = spec(node, sender, name, file)
    variable = f"rx_{identifier(sender)}_{identifier(name)}"
    node.includes.add("core_s/StaticSchedule.h")
    node.includes.add("core_s/StaticShareReceiver.h")
    node.objects.append(
        f"//share_rx: {name} from {sender}\n"
        f"static StaticShareReceiver<State,\n"
        "\tstatic_receipt_t<" + ", ".join(f'"{field}"' for field in receipt) + ">,\n"
        f"{node.keys(devices)}> {variable};"
    )
    node.inits.append(f"{variable}.init(state, Service::{service}, {named}, {cpp(file['period'])})")
    node.runs.append(f"if (static_schedule_t<period, {cpp(file['period'])}, 0>::due(time))\n\t{variable}.dispatch(time);")


def sender(node, variable, comment, file, devices, service, frame, kind):
    """A frame a node sends, a share or a telemetry: on its period and phase, while its gates are all true."""
    due = f"static_schedule_t<period, {cpp(file['period'])}, {cpp(file.get('phase', '0'))}>::due(time)"
    if file.get("gates"):
        due += " && static_gates_t<" + ", ".join(f'"{gate}"' for gate in file["gates"]) + ">::open(state)"
    named, facts = spec(node, node.name, frame, file)

    node.includes.add("core_s/StaticSchedule.h")
    node.includes.add("core_s/StaticShareSender.h")
    node.objects.append(f"//{comment}\nstatic StaticShareSender<State,\n{node.keys(devices)}> {variable};")
    node.inits.append(f"{variable}.init(state, Service::{service}, {named}, {cpp(file['period'])})")
    node.runs.append(f"if ({due})\n\t{variable}.dispatch(time);")
    found = node.vehicle.services.get(service, {})
    node.frames.append({
        "sender": node.name, "name": frame, "kind": kind, "service": service,
        "address": found.get("address"), "port": int(found.get("port", 0)), **facts,
        "devices": [[name, type_code] for name, type_code in devices],
    })


def share_tx(node, item):
    """The entry of a node's dispatch that sends a share."""
    name = item["share"]
    file, link = share(node, name)
    devices = [pair for device in file["devices"] for pair in node.vehicle.expand(device["name"], device["type"])]

    # Who takes it: a task's node, or whichever node or task the entry names.
    receiver = node.parent.name if node.parent else item["node"]
    variable = f"tx_{identifier(receiver)}_{identifier(name)}"
    service = f"{node.name}_to_{receiver}{link}"
    alone(node, service, name)
    sender(node, variable, f"share_tx: {name} to {receiver}", file, devices, service, name, "share")
