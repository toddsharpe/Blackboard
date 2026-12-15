"""The booster's three further computers, in the two-stage rocket's names, for grow.py to make one of each a core.

A monitor, s1_mon, at 20 Hz: hears every engine, gathers their chamber pressures into an array and says how old
each engine's word is. A power controller, s1_pwr, at 50 Hz, whose battery is a task's to follow. A recorder,
s1_rec, at 10 Hz, which hears the flight computer, the monitor and the power controller while the core flies.
"""

import textwrap

ENGINES = [f"m{index}" for index in range(1, 10)]
KINDS = ["boost_mon", "boost_pwr", "boost_rec"]
SHARES = ["merlin_to_mon", "boost_to_mon", "mon_to_boost", "mon_to_rec", "boost_to_pwr", "pwr_to_boost", "pwr_to_rec", "boost_to_rec"]
INSTANCES = {"s1_mon": "mon", "s1_pwr": "pwr", "s1_rec": "rec"}
OVERRIDES = ["_ctrl", "_operator", "_override"]


def tabs(text, depth):
    """Code written four spaces a level, as the tabs the rest is written in."""
    out = []
    for line in textwrap.dedent(text).strip().split("\n"):
        spaces = len(line) - len(line.lstrip(" "))
        out.append("\t" * (depth + spaces // 4) + line.lstrip(" ") if line.strip() else "")
    return "\n".join(out)


def header(name, comment, tokens, body, includes=()):
    """A block's header: what every block has, around the dispatch that is its own."""
    extra = "".join(f"#include <{include}>\n" for include in includes)
    return (
        "#pragma once\n\n"
        f"{extra}{chr(10) if extra else ''}"
        '#include "core_s/StaticPort.h"\n'
        '#include "core/time.h"\n\n'
        "namespace Block\n{\n"
        f"\t/*\n\t * {name}. {comment}\n\t */\n"
        "\ttemplate <typename T_Blackboard, typename T_Params, typename T_Input, typename T_Output, typename T_State>\n"
        f"\tclass {name}\n\t{{\n"
        f"\t\t//Its tokens: one for each param and port {name}_block.yaml lists.\n"
        f'\t\t#include "{tokens}/{name}_tokens.h"\n\n'
        "\tpublic:\n"
        f"\t\tconstexpr {name}() :\n\t\t\tblackboard()\n\t\t{{\n\n\t\t}}\n\n"
        "\t\tbool init(T_Blackboard& blackboard)\n\t\t{\n\t\t\tthis->blackboard = &blackboard;\n\t\t\treturn true;\n\t\t}\n\n"
        "\t\tvoid dispatch(const nano_t time)\n\t\t{\n\t\t\tT_Blackboard& b = *blackboard;\n"
        f"{tabs(body, 3)}\n"
        "\t\t}\n\n"
        "\tprivate:\n\t\tT_Blackboard* blackboard;\n\t};\n}\n"
    )


def ports(title, entries):
    if not entries:
        return ""
    return f"{title}:\n" + "".join(f"  - {{ name: {name}, type: {type_text if '[' not in type_text else chr(34) + type_text + chr(34)} }}\n" for name, type_text in entries)


def block(model, folder, name, comment, body, params=(), inputs=(), outputs=(), state=(), includes=()):
    """A block: its file and its header, the vehicle's when folder is blocks and a kind's otherwise."""
    target = model / folder
    target.mkdir(parents=True, exist_ok=True)
    (target / f"{name}_block.yaml").write_text(f"# {comment}\nname: {name}\n" + ports("params", params) + ports("inputs", inputs) + ports("outputs", outputs) + ports("state", state))
    (target / f"{name}.h").write_text(header(name, comment, folder, body, includes))


def device(name, type_text):
    return f"  - {{ name: {name}, type: {chr(34) + type_text + chr(34) if '[' in type_text else type_text} }}"


def commanded(name, type_text):
    """A device a block writes on a node that takes commands: itself and what an operator may set."""
    return [device(name, type_text)] + [device(name + suffix, "bool" if suffix == "_override" else type_text) for suffix in OVERRIDES]


def cycle():
    return [device(name + suffix, type_text) for name, type_text in (("CycleTime", "i64"), ("SkippedCycles", "u32"), ("Latency", "i64")) for suffix in ("", "_ctrl", "_operator")]


def text(*parts):
    out = []
    for part in parts:
        out.extend(part if isinstance(part, list) else [part])
    return "\n".join(out) + "\n"


def write(model, path, *parts):
    target = model / path
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_text(text(*parts))


def insert(model, path, before, *parts, after=False):
    """A file of the two-stage rocket's with lines put in, before a line of its own or after it."""
    target = model / path
    old = target.read_text()
    assert old.count(before) == 1, before
    new = text(*parts)
    target.write_text(old.replace(before, before + new if after else new + before))


def telemetry(name, node, devices, imports=(), period="TelemetryPeriod", extra=()):
    return text(f"name: {name}", "imports:", "  - services_svc", "  - falcon_const", f"  - {node}_node", [f"  - {item}" for item in imports], f"period: {period}", list(extra), "service: telem_general", "devices:", devices)


def node_start(kind, period, tasks=()):
    return [f"name: {kind}", "imports:", "  - falcon_const", f"period: {period}"] + (["tasks:"] + [f"  - {task}" for task in tasks] if tasks else []) + [
        "dispatch:", "  - block: Cycle", "    bind:", "      Period: period", f"  - commands: {kind}_commands"]


def fresh(name, sender, share, output):
    return ["  - block: Fresh", f"    name: {name}", "    bind:", "      Within: CommsTimeout", f"      Count: rx.{sender}.{share}.count", f"      Time: rx.{sender}.{share}.time", f"      Fresh: {output}"]


def drops(name, sender, share, output):
    return ["  - block: Drops", f"    name: {name}", "    bind:", f"      Connected: rx.{sender}.{share}.connected", f"      Count: {output}"]


def machine(name, start, running, end, start_when, end_when, phase=None, settle=None):
    """A machine of three states and one output: off until the core flies, on while it does, off once it is down."""
    last = [f"  - name: {end}", "    sequence:", "      - { time: 0, set: { " + running[1] + ": false } }"]
    middle = [f"  - name: {running[0]}", f"    transitions: {{ STOP: {settle[0] if settle else end} }}"] + ([f"    phase: {phase[0]}"] if phase else []) + ["    sequence:", "      - { time: 0, set: { " + running[1] + ": true } }"]
    if settle:
        middle += [f"  - name: {settle[0]}", f"    transitions: {{ SETTLED: {end} }}", "    sequence:", f"      - {{ time: {settle[1]}, timeout: SETTLED }}"]
    return text(
        f"name: {name}", "outputs:", f"  - {{ name: {running[1]}, type: bool }}", "triggers:",
        "  - name: start", "    command: START", "    when_1:", [f"      - {condition}" for condition in start_when],
        "  - name: stop", "    command: STOP", "    when_all:", [f"      - {condition}" for condition in end_when],
        "states:", f"  - name: {start}", f"    transitions: {{ START: {running[0]} }}", "    sequence:", "      - { time: 0, set: { " + running[1] + ": false } }",
        middle, last,
        ["phases:", f"  {phase[0]}:"] + [f"    - {entry}" for entry in phase[1]] if phase else [],
    )


def write_blocks(model):
    block(model, "blocks", "Drops", "Counts the times a link that was connected stopped being so.", """
        const bool connected = b[Connected];
        if (b[Was] && !connected)
            b[Total] = b[Total] + 1;
        b[Was] = connected;
        b[Count] = b[Total];
    """, inputs=[("Connected", "bool")], outputs=[("Count", "u32")], state=[("Was", "bool"), ("Total", "u32")])

    block(model, "nodes/boost_mon/blocks", "Gather", "Gathers the values it reads into an array, with zero where it reads none.", """
        for (size_t i = 0; i < Out.count; i++)
            b[Out[i]] = i < In.count ? b[In[i]] : 0.0f;
    """, inputs=[("In", "f32[]")], outputs=[("Out", "f32[9]")])

    block(model, "nodes/boost_mon/blocks", "Spread", "The least, the greatest and the mean of an array's values.", """
        float least = b[Values[0]];
        float greatest = b[Values[0]];
        float sum = 0.0f;
        for (size_t i = 0; i < Values.count; i++)
        {
            const float value = b[Values[i]];
            least = std::min(least, value);
            greatest = std::max(greatest, value);
            sum += value;
        }
        b[Min] = least;
        b[Max] = greatest;
        b[Mean] = sum / Values.count;
    """, inputs=[("Values", "f32[9]")], outputs=[("Min", "f32"), ("Max", "f32"), ("Mean", "f32")], includes=["algorithm"])

    block(model, "nodes/boost_mon/blocks", "Ages", "How old each sender's last frame is by the cycle time it was sent with, and the oldest of them.", """
        int64_t oldest = 0;
        for (size_t i = 0; i < Age.count; i++)
        {
            //A sender not heard yet has no age.
            const int64_t age = i < Stamps.count && b[Counts[i]] > 0 ? b[CycleTime] - b[Stamps[i]] : 0;
            b[Age[i]] = age;
            oldest = std::max(oldest, age);
        }
        b[Oldest] = oldest;
    """, inputs=[("Counts", "u32[]"), ("Stamps", "i64[]"), ("CycleTime", "i64")], outputs=[("Age", "i64[9]"), ("Oldest", "i64")], includes=["algorithm", "cstdint"])

    block(model, "nodes/boost_pwr/blocks", "Load", "The current the core draws: a base on its own battery, and more for each group of engines it runs.", """
        float amps = 0.0f;
        if (b[Internal])
        {
            amps = Base;
            for (size_t i = 0; i < Running.count; i++)
                amps += b[Running[i]] ? Each : 0.0f;
        }
        b[Amps] = amps;
    """, params=[("Base", "f32"), ("Each", "f32")], inputs=[("Internal", "bool"), ("Running", "bool[]")], outputs=[("Amps", "f32")])

    block(model, "nodes/boost_pwr/blocks", "Battery", "A battery: the charge its load has left it, as a part of its capacity, and its voltage.", """
        //What a load draws in one period, in amp seconds.
        const float used = std::min(b[Used] + b[Load] * (static_cast<float>(Period) / 1000000000), static_cast<float>(Capacity));
        const float charge = 1.0f - used / Capacity;
        b[Used] = used;
        b[Charge] = charge;
        b[Voltage] = 24.0f + 4.8f * charge - 0.02f * b[Load];
    """, params=[("Period", "i64"), ("Capacity", "f32")], inputs=[("Load", "f32")], outputs=[("Charge", "f32"), ("Voltage", "f32")], state=[("Used", "f32")], includes=["algorithm"])

    block(model, "nodes/boost_rec/blocks", "Tally", "Counts the cycles it is active in.", """
        if (b[Active])
            b[Total] = b[Total] + 1;
        b[Frames] = b[Total];
    """, inputs=[("Active", "bool")], outputs=[("Frames", "u32")], state=[("Total", "u32")])


def write_monitor(model, engine_period):
    kind = "boost_mon"
    write(model, f"nodes/{kind}/{kind}_node.yaml",
        node_start(kind, "50_000_000"),
        "  - share_rx: { node: s1_fc, share: boost_to_mon }",
        [f"  - share_rx: {{ node: {engine}, share: merlin_to_mon }}" for engine in ENGINES],
        f"  - alarms: {kind}_alarms",
        "  - machine: watch",
        "  - block: Gather", "    bind:", f"      In: [{', '.join(f'{engine}.chamber.pressure' for engine in ENGINES)}]", "      Out: mon.pressure",
        "  - block: Spread", "    bind:", "      Values: mon.pressure", "      Min: mon.min", "      Max: mon.max", "      Mean: mon.mean",
        "  - block: Ages", "    bind:",
        f"      Counts: [{', '.join(f'rx.{engine}.merlin_to_mon.count' for engine in ENGINES)}]",
        f"      Stamps: [{', '.join(f'rx.{engine}.merlin_to_mon.stamp' for engine in ENGINES)}]",
        "      Age: mon.age", "      Oldest: mon.oldest",
        fresh("FcLink", "s1_fc", "boost_to_mon", "comms.fc"),
        drops("EngineDrops", "m1", "merlin_to_mon", "link.m1.drops"),
        drops("FcDrops", "s1_fc", "boost_to_mon", "link.fc.drops"),
        "  - share_tx: { node: s1_fc, share: mon_to_boost }",
        "  - share_tx: { node: s1_rec, share: mon_to_rec }",
        f"  - telemetry: {kind}_telemetry",
    )
    write(model, f"nodes/{kind}/commands/{kind}_commands.yaml", f"name: {kind}_commands", "imports:", "  - services_svc", f"service: cmd_{kind}")
    write(model, f"nodes/{kind}/sm/watch_sm.yaml", machine("watch", "Idle", ("Watching", "active"), "Done", ["s1_fc.flight.current_state == Ascent"], ["s1_fc.flight.current_state == Landed"], phase=("Check", ["Spread"])).rstrip("\n"))
    write(model, f"nodes/{kind}/alarms/{kind}_alarms.yaml",
        f"name: {kind}_alarms", "imports:", "  - falcon_const", "alarms:",
        "  - name: engine_stale", "    when_all:", "      - { value1: mon.oldest, op: gt, value2: StaleLimit, persistence: 2 }",
        "  - name: fc_link_lost", "    when_all:", "      - { value1: comms.fc, op: eq, value2: false, persistence: 4 }",
        "  - name: late_cycle", "    when_1:", "      - { value1: Latency, op: gt, value2: period / 2, persistence: 1 }", "      - { value1: SkippedCycles, op: gt, value2: 0, persistence: 1 }",
    )
    write(model, f"nodes/{kind}/telem/{kind}_telemetry_telem.yaml", telemetry(f"{kind}_telemetry", kind, [
        device("watch.current_state", f"{kind}.watch_State"), *cycle(),
        device("mon.pressure", "f32[9]"), device("mon.age", "i64[9]"),
        *commanded("mon.oldest", "i64"), *commanded("mon.min", "f32"), *commanded("mon.max", "f32"), *commanded("mon.mean", "f32"),
        *commanded("watch.active", "bool"), *commanded("comms.fc", "bool"), *commanded("link.m1.drops", "u32"), *commanded("link.fc.drops", "u32"),
        *[device(f"rx.{engine}.merlin_to_mon.{what}", type_text) for engine in ENGINES for what, type_text in (("count", "u32"), ("connected", "bool"))],
        device("rx.s1_fc.boost_to_mon.count", "u32"), device("rx.rejected", "u32"),
    ]).rstrip("\n"))

    write(model, "share/merlin_to_mon_share.yaml", "name: merlin_to_mon", "imports:", "  - merlin_node", f"period: {engine_period}", "devices:",
        device("engine.current_state", "merlin.engine_State"), device("chamber.pressure", "f32"))
    write(model, "share/boost_to_mon_share.yaml", "name: boost_to_mon", "imports:", "  - boost_fc_node", "period: 50_000_000", "devices:",
        device("flight.current_state", "boost_fc.flight_State"), device("health.thrust_ok", "bool"))
    write(model, "share/mon_to_boost_share.yaml", "name: mon_to_boost", "imports:", f"  - {kind}_node", "period: 50_000_000", "devices:",
        device("watch.current_state", f"{kind}.watch_State"), device("watch.active", "bool"), device("mon.pressure", "f32[9]"),
        device("mon.min", "f32"), device("mon.max", "f32"), device("mon.mean", "f32"), device("mon.oldest", "i64"))
    write(model, "share/mon_to_rec_share.yaml", "name: mon_to_rec", "period: 100_000_000", "phase: 50_000_000", "gates:", "  - watch.active", "devices:",
        device("mon.pressure", "f32[9]"), device("mon.age", "i64[9]"), device("mon.mean", "f32"), device("mon.oldest", "i64"))


def write_power(model, task_period):
    kind = "boost_pwr"
    write(model, f"nodes/{kind}/{kind}_node.yaml",
        node_start(kind, "20_000_000", tasks=["bms"]),
        "  - share_rx: { node: s1_fc, share: boost_to_pwr }",
        "  - share_rx: { node: bms, share: bms_to_pwr }",
        f"  - alarms: {kind}_alarms",
        "  - machine: bus",
        "  - block: Load", "    bind:", "      Base: BusBase", "      Each: BusEach", "      Internal: bus.internal",
        "      Running: [s1_fc.flight.engines.center, s1_fc.flight.engines.inner, s1_fc.flight.engines.outer]", "      Amps: bus.load",
        fresh("FcLink", "s1_fc", "boost_to_pwr", "comms.fc"),
        "  - share_tx: { node: bms, share: pwr_to_bms }",
        "  - share_tx: { node: s1_fc, share: pwr_to_boost }",
        "  - share_tx: { node: s1_rec, share: pwr_to_rec }",
        f"  - telemetry: {kind}_telemetry",
    )
    write(model, f"nodes/{kind}/commands/{kind}_commands.yaml", f"name: {kind}_commands", "imports:", "  - services_svc", f"service: cmd_{kind}")
    write(model, f"nodes/{kind}/sm/bus_sm.yaml", machine("bus", "Ground", ("Internal", "internal"), "Safed",
        ["s1_fc.flight.current_state == Startup", "s1_fc.flight.current_state == Ascent"], ["s1_fc.flight.current_state == Landed"], settle=("Safing", "200_000_000")).rstrip("\n"))
    write(model, f"nodes/{kind}/alarms/{kind}_alarms.yaml",
        f"name: {kind}_alarms", "imports:", "  - falcon_const", "alarms:",
        "  - name: bus_low", "    when_all:", "      - { value1: bus.internal, op: eq, value2: true, persistence: 1 }", "      - { value1: bat.voltage, op: lt, value2: BusLow, persistence: 5 }",
        "  - name: fc_link_lost", "    when_all:", "      - { value1: comms.fc, op: eq, value2: false, persistence: 10 }",
    )
    write(model, f"nodes/{kind}/task/bms_task.yaml",
        "# The battery's follower: what the core's load has left of its charge.", "name: bms", "imports:", "  - falcon_const", f"period: {task_period}", "dispatch:",
        f"  - share_rx: {{ node: {kind}, share: pwr_to_bms }}",
        "  - block: Battery", "    bind:", "      Period: period", "      Capacity: BatteryCapacity", "      Load: bus.load", "      Charge: bat.charge", "      Voltage: bat.voltage",
        f"  - share_tx: {{ node: {kind}, share: bms_to_pwr }}",
    )
    write(model, f"nodes/{kind}/share/pwr_to_bms_share.yaml", "name: pwr_to_bms", "period: 20_000_000", "devices:", device("bus.load", "f32"))
    write(model, f"nodes/{kind}/share/bms_to_pwr_share.yaml", "name: bms_to_pwr", "period: 20_000_000", "devices:", device("bat.charge", "f32"), device("bat.voltage", "f32"))
    write(model, f"nodes/{kind}/telem/{kind}_telemetry_telem.yaml", telemetry(f"{kind}_telemetry", kind, [
        device("bus.current_state", f"{kind}.bus_State"), *cycle(),
        *commanded("bus.internal", "bool"), *commanded("bus.load", "f32"), *commanded("comms.fc", "bool"),
        device("bat.charge", "f32"), device("bat.voltage", "f32"),
        device("rx.bms.bms_to_pwr.count", "u32"), device("rx.bms.bms_to_pwr.connected", "bool"), device("rx.s1_fc.boost_to_pwr.count", "u32"),
    ]).rstrip("\n"))

    write(model, "share/boost_to_pwr_share.yaml", "name: boost_to_pwr", "imports:", "  - boost_fc_node", "period: 20_000_000", "devices:",
        device("flight.current_state", "boost_fc.flight_State"), device("flight.engines.center", "bool"), device("flight.engines.inner", "bool"), device("flight.engines.outer", "bool"))
    write(model, "share/pwr_to_boost_share.yaml", "name: pwr_to_boost", "imports:", f"  - {kind}_node", "period: 40_000_000", "phase: 20_000_000", "devices:",
        device("bus.current_state", f"{kind}.bus_State"), device("bus.internal", "bool"), device("bus.load", "f32"), device("bat.charge", "f32"), device("bat.voltage", "f32"))
    write(model, "share/pwr_to_rec_share.yaml", "name: pwr_to_rec", "period: 100_000_000", "gates:", "  - bus.internal", "devices:",
        device("bus.load", "f32"), device("bat.charge", "f32"), device("bat.voltage", "f32"))


def write_recorder(model):
    kind = "boost_rec"
    write(model, f"nodes/{kind}/{kind}_node.yaml",
        node_start(kind, "100_000_000"),
        "  - share_rx: { node: s1_fc, share: boost_to_rec }",
        "  - share_rx: { node: s1_mon, share: mon_to_rec }",
        "  - share_rx: { node: s1_pwr, share: pwr_to_rec }",
        f"  - alarms: {kind}_alarms",
        "  - machine: record",
        "  - block: Tally", "    bind:", "      Active: record.active", "      Frames: log.frames",
        fresh("MonLink", "s1_mon", "mon_to_rec", "comms.mon"),
        fresh("PwrLink", "s1_pwr", "pwr_to_rec", "comms.pwr"),
        f"  - telemetry: {kind}_telemetry",
        f"  - telemetry: {kind}_log",
    )
    write(model, f"nodes/{kind}/commands/{kind}_commands.yaml", f"name: {kind}_commands", "imports:", "  - services_svc", f"service: cmd_{kind}")
    write(model, f"nodes/{kind}/sm/record_sm.yaml", machine("record", "Idle", ("Recording", "active"), "Done", ["s1_fc.flight.current_state == Ascent"], ["s1_fc.flight.current_state == Landed"]).rstrip("\n"))
    write(model, f"nodes/{kind}/alarms/{kind}_alarms.yaml",
        f"name: {kind}_alarms", "alarms:",
        "  - name: mon_link_lost", "    when_all:", "      - { value1: record.active, op: eq, value2: true, persistence: 10 }", "      - { value1: comms.mon, op: eq, value2: false, persistence: 10 }",
        "  - name: pwr_link_lost", "    when_all:", "      - { value1: record.active, op: eq, value2: true, persistence: 10 }", "      - { value1: comms.pwr, op: eq, value2: false, persistence: 10 }",
    )
    receipts = [device(f"rx.{sender}.{share}.{what}", type_text) for sender, share in (("s1_fc", "boost_to_rec"), ("s1_mon", "mon_to_rec"), ("s1_pwr", "pwr_to_rec")) for what, type_text in (("count", "u32"), ("connected", "bool"))]
    write(model, f"nodes/{kind}/telem/{kind}_telemetry_telem.yaml", telemetry(f"{kind}_telemetry", kind, [
        device("record.current_state", f"{kind}.record_State"), *cycle(),
        *commanded("record.active", "bool"), *commanded("log.frames", "u32"), *commanded("comms.mon", "bool"), *commanded("comms.pwr", "bool"), *receipts,
    ]).rstrip("\n"))
    write(model, f"nodes/{kind}/telem/{kind}_log_telem.yaml", telemetry(f"{kind}_log", kind, [
        device("CycleTime", "i64"), device("log.frames", "u32"),
        device("s1_fc.health.thrust_ok", "bool"), device("s1_fc.link.mon.drops", "u32"),
        device("s1_mon.mon.pressure", "f32[9]"), device("s1_mon.mon.age", "i64[9]"), device("s1_mon.mon.mean", "f32"), device("s1_mon.mon.oldest", "i64"),
        device("s1_pwr.bus.load", "f32"), device("s1_pwr.bat.charge", "f32"), device("s1_pwr.bat.voltage", "f32"),
    ], period="200_000_000", extra=["phase: 100_000_000", "gates:", "  - record.active"]).rstrip("\n"))

    write(model, "share/boost_to_rec_share.yaml", "name: boost_to_rec", "imports:", "  - boost_fc_node", "period: 100_000_000", "devices:",
        device("flight.current_state", "boost_fc.flight_State"), device("health.thrust_ok", "bool"), device("health.engines_ready", "bool"), device("link.mon.drops", "u32"))


def write_flight_computer(model):
    """The flight computer hears its monitor and its power controller, and counts how often each link drops."""
    node = "nodes/boost_fc/boost_fc_node.yaml"
    insert(model, node, "  - share_rx: { node: s2_fc, share: upper_to_boost }\n",
        "  - share_rx: { node: s1_mon, share: mon_to_boost }",
        "  - share_rx: { node: s1_pwr, share: pwr_to_boost }", after=True)
    insert(model, node, "  - telemetry: boost_fc_telemetry\n",
        fresh("MonLink", "s1_mon", "mon_to_boost", "comms.mon"),
        fresh("PwrLink", "s1_pwr", "pwr_to_boost", "comms.pwr"),
        drops("MonDrops", "s1_mon", "mon_to_boost", "link.mon.drops"),
        drops("PwrDrops", "s1_pwr", "pwr_to_boost", "link.pwr.drops"),
        drops("GncDrops", "s1_gnc", "boost_gnc_to_fc", "link.gnc.drops"),
        drops("EngineDrops", "m1", "merlin_to_boost", "link.m1.drops"),
        drops("PadDrops", "pad1", "pad_to_boost", "link.pad.drops"),
        "  - share_tx: { node: s1_mon, share: boost_to_mon }",
        "  - share_tx: { node: s1_pwr, share: boost_to_pwr }",
        "  - share_tx: { node: s1_rec, share: boost_to_rec }")
    alarms = model / "nodes/boost_fc/alarms/boost_fc_alarms.yaml"
    alarms.write_text(alarms.read_text().rstrip("\n") + "\n" + text(
        "  - name: mon_link_lost", "    when_all:", "      - { value1: comms.mon, op: eq, value2: false, persistence: 50 }",
        "  - name: bus_low", "    when_all:", "      - { value1: s1_pwr.bus.internal, op: eq, value2: true, persistence: 1 }", "      - { value1: s1_pwr.bat.voltage, op: lt, value2: BusLow, persistence: 5 }"))
    telem = model / "nodes/boost_fc/telem/boost_fc_telemetry_telem.yaml"
    telem.write_text(telem.read_text().rstrip("\n") + "\n" + text(
        commanded("comms.mon", "bool"), commanded("comms.pwr", "bool"),
        [line for name in ("mon", "pwr", "gnc", "m1", "pad") for line in commanded(f"link.{name}.drops", "u32")],
        device("s1_mon.mon.pressure", "f32[9]"), device("s1_mon.mon.oldest", "i64"), device("s1_mon.mon.mean", "f32"),
        device("s1_pwr.bat.charge", "f32"), device("s1_pwr.bat.voltage", "f32"), device("s1_pwr.bus.load", "f32"),
        device("rx.s1_mon.mon_to_boost.count", "u32"), device("rx.s1_pwr.pwr_to_boost.count", "u32"), device("rx.m1.merlin_to_boost.count", "u32"), device("rx.rejected", "u32")))


def apply(model, engine_period="50_000_000", task_period="20_000_000"):
    """Adds the three computers to the two-stage rocket's model, in place."""
    constants = model / "imports/falcon_const.yaml"
    constants.write_text(constants.read_text().rstrip("\n") + "\n" + text(
        "  StaleLimit: 200_000_000", "  BusBase: 4.0", "  BusEach: 6.0", "  BatteryCapacity: 4000.0", "  BusLow: 24.5"))
    write_blocks(model)
    write_monitor(model, engine_period)
    write_power(model, task_period)
    write_recorder(model)
    write_flight_computer(model)
    insert(model, "nodes/merlin/merlin_node.yaml", "  - telemetry: merlin_telemetry\n", "  - share_tx: { node: s1_mon, share: merlin_to_mon }")
