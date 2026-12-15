#!/usr/bin/env python3
"""Grows the falcon: writes the model of a rocket of several booster cores from the two-stage one.

Usage: grow.py <the two-stage model's folder> <the folder to write, named src_falcon> --cores N

Every core is the two-stage rocket's booster again: its own flight computer, guidance, nine engines, fins,
mechanisms and flight termination, and the monitor, power controller and recorder depth.py adds. The upper stage has
an engine for each core, and weighs that many times as much, so the stack flies the path the two-stage one does and
each core comes back the way its booster did.

A kind names the nodes it talks to, so each core has kinds of its own: boost_fc_a is core a's flight computer.
"""

import argparse
import re
import shutil
import tempfile
from pathlib import Path

import depth
import sim

CORE_KINDS = ["boost_fc", "boost_gnc", "merlin", "fin", "boost_mech"]
CORE_SHARES = [
    "boost_fc_to_gnc", "boost_gnc_to_fc", "boost_to_fin", "boost_to_mech", "boost_to_merlin", "boost_to_pad",
    "boost_to_upper", "fin_to_boost", "mech_to_boost", "merlin_to_boost",
]
SUFFIXES = ["_node", "_telem", "_share", "_sm"]
IDENTIFIER = re.compile(r"[A-Za-z_][A-Za-z0-9_]*")
OVERRIDES = ["_ctrl", "_operator", "_override"]


class Core:
    """One booster core: its letter, and what each name of the two-stage booster is on it."""

    def __init__(self, letter):
        self.letter = letter
        self.fc = f"{letter}_fc"
        self.gnc = f"{letter}_gnc"
        self.mech = f"{letter}_mech"
        self.afts = f"{letter}_afts"
        self.engines = [f"{letter}m{index}" for index in range(1, 10)]
        self.fins = [f"{letter}fin1", f"{letter}fin2"]
        self.mon = f"{letter}_mon"
        self.pwr = f"{letter}_pwr"
        self.rec = f"{letter}_rec"
        self.kinds = {kind: f"{kind}_{letter}" for kind in CORE_KINDS}

        self.names = {"s1_fc": self.fc, "s1_gnc": self.gnc, "s1_mech": self.mech, "s1_afts": self.afts, "fin1": self.fins[0], "fin2": self.fins[1]}
        self.names.update({"s1_mon": self.mon, "s1_pwr": self.pwr, "s1_rec": self.rec})
        self.names.update({f"m{index}": engine for index, engine in enumerate(self.engines, 1)})
        for kind, stamped in self.kinds.items():
            if kind != "fin":
                self.names[kind] = stamped
            for part in ("node", "commands", "telemetry", "alarms"):
                self.names[f"{kind}_{part}"] = f"{stamped}_{part}"
            self.names[f"cmd_{kind}"] = f"cmd_{stamped}"
        for share in CORE_SHARES:
            self.names[share] = f"{share}_{letter}"

    def stamp(self, text):
        """A file of the booster's, as this core's."""
        text = IDENTIFIER.sub(lambda found: self.names.get(found.group(0), found.group(0)), text)
        text = re.sub(r"\bfin\.fins_(State|Phase|Command)\b", rf"{self.kinds['fin']}.fins_\1", text)
        return re.sub(r"\Aname: fin$", f"name: {self.kinds['fin']}", text, flags=re.MULTILINE)

    def stem(self, stem):
        """A file's name, without its ending, as this core's."""
        for suffix in [""] + SUFFIXES:
            base = stem[:len(stem) - len(suffix)] if suffix else stem
            if stem.endswith(suffix) and (base in self.names or base in self.kinds):
                return self.names.get(base, self.kinds.get(base)) + suffix
        return stem


def lines(*parts):
    """Lines and lists of lines as one text."""
    out = []
    for part in parts:
        out.extend(part if isinstance(part, list) else [part])
    return "\n".join(out) + "\n"


def with_overrides(name, type_text):
    """A device a block writes on a node that takes commands, as telemetry lists it: itself and what an operator may set."""
    return [f"  - {{ name: {name}, type: {type_text} }}"] + [f"  - {{ name: {name}{suffix}, type: {'bool' if suffix == '_override' else type_text} }}" for suffix in OVERRIDES]


def cycle_devices():
    """The Cycle block's devices, as every node's telemetry lists them."""
    out = []
    for name, type_text in (("CycleTime", "i64"), ("SkippedCycles", "u32"), ("Latency", "i64")):
        out += [f"  - {{ name: {name}, type: {type_text} }}", f"  - {{ name: {name}_ctrl, type: {type_text} }}", f"  - {{ name: {name}_operator, type: {type_text} }}"]
    return out


def cycle_overrides():
    return [f"  - {{ name: {name}_override, type: bool }}" for name in ("CycleTime", "SkippedCycles", "Latency")]


def stamp_cores(seed, out, cores):
    """Each core's kinds and shares, from the booster's, and the booster's own taken away."""
    for kind in CORE_KINDS:
        # A kind's blocks are every core's, so they move to the vehicle's.
        blocks = seed / "nodes" / kind / "blocks"
        if blocks.exists():
            target = out / "blocks" / kind
            target.mkdir(parents=True, exist_ok=True)
            for path in sorted(blocks.iterdir()):
                (target / path.name).write_text(path.read_text().replace(f'"nodes/{kind}/blocks/', f'"blocks/{kind}/'))

        for core in cores:
            for path in sorted((seed / "nodes" / kind).rglob("*")):
                if path.is_dir() or "blocks" in path.relative_to(seed).parts:
                    continue
                relative = path.relative_to(seed / "nodes" / kind)
                target = out / "nodes" / core.kinds[kind] / relative.parent / (core.stem(path.stem) + path.suffix)
                target.parent.mkdir(parents=True, exist_ok=True)
                target.write_text(core.stamp(path.read_text()))
        shutil.rmtree(out / "nodes" / kind)

    for share in CORE_SHARES:
        path = seed / "share" / f"{share}_share.yaml"
        for core in cores:
            (out / "share" / f"{core.names[share]}_share.yaml").write_text(core.stamp(path.read_text()))
        (out / "share" / path.name).unlink()


def write_pad(out, cores, vacuums):
    """The pad, which counts down for every core at once."""
    afts = [core.afts for core in cores] + ["s2_afts"]
    first = cores[0]
    node = lines(
        "name: pad",
        "imports:",
        "  - falcon_const",
        "period: 10_000_000",
        "dispatch:",
        "  - block: Cycle",
        "    bind:",
        "      Period: period",
        "  - commands: pad_commands",
        [f"  - share_rx: {{ node: {core.fc}, share: {core.names['boost_to_pad']} }}" for core in cores],
        [f"  - share_rx: {{ node: {name}, share: afts_to_pad }}" for name in afts],
        "  - machine: countdown",
        "  - block: PadRead",
        [line for core in cores for line in [
            "  - block: Fresh",
            f"    name: FcLink_{core.letter}",
            "    bind:",
            "      Within: CommsTimeout",
            f"      Count: rx.{core.fc}.{core.names['boost_to_pad']}.count",
            f"      Time: rx.{core.fc}.{core.names['boost_to_pad']}.time",
            f"      Fresh: comms.{core.fc}",
        ]],
        "  - block: All",
        "    name: FcLinks",
        "    bind:",
        f"      Flags: [{', '.join(f'comms.{core.fc}' for core in cores)}]",
        "      Result: comms.fc",
        "  - block: All",
        "    name: CoresReady",
        "    bind:",
        f"      Flags: [{', '.join(f'{core.fc}.flight.ready' for core in cores)}]",
        "      Result: health.cores_ready",
        "  - block: All",
        "    name: ThrustOk",
        "    bind:",
        f"      Flags: [{', '.join(f'{core.fc}.health.thrust_ok' for core in cores)}]",
        "      Result: health.thrust_ok",
        "  - block: All",
        "    name: AftsArmed",
        "    bind:",
        f"      Flags: [{', '.join(f'{name}.afts.armed' for name in afts)}]",
        "      Result: health.afts_armed",
        "  - block: PadWrite",
        "    bind:",
        "      Release: countdown.release",
        [f"  - share_tx: {{ node: {core.fc}, share: pad_to_boost }}" for core in cores],
        [f"  - share_tx: {{ node: {name}, share: pad_to_afts }}" for name in afts],
        "  - telemetry: pad_telemetry",
    )
    (out / "nodes/pad/pad_node.yaml").write_text(node)

    machine = (out / "nodes/pad/sm/countdown_sm.yaml").read_text()
    machine = machine.replace("      - s1_fc.flight.ready == true\n      - s1_fc.s2_fc.flight.ready == true\n", f"      - health.cores_ready == true\n      - {first.fc}.s2_fc.flight.ready == true\n")
    machine = machine.replace("      - s1_afts.afts.armed == true\n      - s2_afts.afts.armed == true\n", "      - health.afts_armed == true\n")
    machine = machine.replace("      - s1_fc.health.thrust_ok == true\n", "      - health.thrust_ok == true\n")
    assert "s1_" not in machine
    (out / "nodes/pad/sm/countdown_sm.yaml").write_text(machine)

    telemetry = lines(
        "name: pad_telemetry",
        "imports:",
        "  - services_svc",
        "  - falcon_const",
        "  - pad_node",
        [f"  - {core.kinds['boost_fc']}_node" for core in cores],
        "  - afts_node",
        "period: TelemetryPeriod",
        "service: telem_general",
        "devices:",
        "  - { name: countdown.current_state, type: pad.countdown_State }",
        [f"  - {{ name: {core.fc}.flight.current_state, type: {core.kinds['boost_fc']}.flight_State }}" for core in cores],
        [f"  - {{ name: {name}.afts.current_state, type: afts.afts_State }}" for name in afts],
        cycle_devices(),
        [f"  - {{ name: {core.fc}.flight.ready, type: bool }}" for core in cores],
        [f"  - {{ name: {core.fc}.health.thrust_ok, type: bool }}" for core in cores],
        f"  - {{ name: {first.fc}.s2_fc.flight.ready, type: bool }}",
        "  - { name: cmd.start, type: bool }",
        with_overrides("clamps.open", "bool"),
        with_overrides("comms.fc", "bool"),
        with_overrides("health.cores_ready", "bool"),
        with_overrides("health.thrust_ok", "bool"),
        with_overrides("health.afts_armed", "bool"),
        with_overrides("countdown.release", "bool"),
        cycle_overrides(),
    )
    (out / "nodes/pad/telem/pad_telemetry_telem.yaml").write_text(telemetry)


def write_upper(out, cores, vacuums):
    """The upper stage's flight computer, which waits for every core and runs an engine for each."""
    node = lines(
        "name: upper_fc",
        "imports:",
        "  - falcon_const",
        "period: 10_000_000",
        "dispatch:",
        "  - block: Cycle",
        "    bind:",
        "      Period: period",
        "  - commands: upper_fc_commands",
        [f"  - share_rx: {{ node: {core.fc}, share: {core.names['boost_to_upper']} }}" for core in cores],
        "  - share_rx: { node: s2_gnc, share: upper_gnc_to_fc }",
        [f"  - share_rx: {{ node: {name}, share: vac_to_upper }}" for name in vacuums],
        "  - share_rx: { node: s2_mech, share: mech_to_upper }",
        "  - alarms: upper_fc_alarms",
        "  - machine: flight",
        "  - block: Fresh",
        "    name: GncLink",
        "    bind:",
        "      Within: CommsTimeout",
        "      Count: rx.s2_gnc.upper_gnc_to_fc.count",
        "      Time: rx.s2_gnc.upper_gnc_to_fc.time",
        "      Fresh: comms.gnc",
        "  - block: All",
        "    name: EnginesReady",
        "    bind:",
        f"      Flags: [{', '.join(f'{name}.engine.ready' for name in vacuums)}]",
        "      Result: health.engines_ready",
        "  - block: All",
        "    name: CoresGone",
        "    bind:",
        f"      Flags: [{', '.join(f'{core.fc}.{core.mech}.sense.separated' for core in cores)}]",
        "      Result: health.cores_gone",
        [f"  - share_tx: {{ node: {core.fc}, share: upper_to_boost }}" for core in cores],
        "  - share_tx: { node: s2_gnc, share: upper_fc_to_gnc }",
        [f"  - share_tx: {{ node: {name}, share: upper_to_vac }}" for name in vacuums],
        "  - share_tx: { node: s2_mech, share: upper_to_mech }",
        "  - telemetry: upper_fc_telemetry",
    )
    (out / "nodes/upper_fc/upper_fc_node.yaml").write_text(node)

    machine = (out / "nodes/upper_fc/sm/flight_sm.yaml").read_text()
    machine = machine.replace("      - mvac.engine.ready == true\n", "      - health.engines_ready == true\n")
    machine = machine.replace("      - mvac.engine.ready == false\n", "      - health.engines_ready == false\n")
    machine = machine.replace("      - s1_fc.flight.current_state == Ascent\n", "".join(f"      - {core.fc}.flight.current_state == Ascent\n" for core in cores))
    machine = machine.replace("      - s1_fc.s1_mech.sense.separated == true\n", "      - health.cores_gone == true\n")
    assert "s1_" not in machine and "mvac." not in machine
    (out / "nodes/upper_fc/sm/flight_sm.yaml").write_text(machine)

    alarms = (out / "nodes/upper_fc/alarms/upper_fc_alarms.yaml").read_text()
    alarms = alarms.replace(
        "    when_all:\n      - { value1: mvac.engine.current_state, op: eq, value2: Fault, persistence: 1 }\n",
        "    when_1:\n" + "".join(f"      - {{ value1: {name}.engine.current_state, op: eq, value2: Fault, persistence: 1 }}\n" for name in vacuums))
    assert "mvac." not in alarms
    (out / "nodes/upper_fc/alarms/upper_fc_alarms.yaml").write_text(alarms)

    telemetry = (out / "nodes/upper_fc/telem/upper_fc_telemetry_telem.yaml").read_text().splitlines()
    grown = []
    for line in telemetry:
        if "boost_fc_node" in line:
            grown += [f"  - {core.kinds['boost_fc']}_node" for core in cores]
        elif "s1_fc." in line:
            grown += [core.stamp(line) for core in cores]
        elif "mvac." in line:
            grown += [line.replace("mvac.", f"{name}.") for name in vacuums]
        elif "comms.gnc, type" in line:
            grown += with_overrides("health.engines_ready", "bool") + with_overrides("health.cores_gone", "bool") + [line]
        else:
            grown.append(line)
    (out / "nodes/upper_fc/telem/upper_fc_telemetry_telem.yaml").write_text("\n".join(grown) + "\n")


def write_services(out, cores, vacuums, kinds, deep):
    """A service for each pair of nodes that talk and each way they do, and one for each kind's commands."""
    services = [
        "  - { name: telem_general, address: 239.255.47.2, port: 27201, limit: show }",
        "  - { name: telem_sim, address: 239.255.47.3, port: 27202, limit: show }",
    ]
    count = 0

    def pair(first, second, shared=False):
        nonlocal count
        for sender, receiver in ((first, second), (second, first)):
            if shared:
                services.append(f"  - {{ name: {sender}_to_{receiver}, shared: true }}")
                continue
            services.append(f"  - {{ name: {sender}_to_{receiver}, address: 239.255.{48 + count // 250}.{1 + count % 250}, port: {28001 + count} }}")
            count += 1

    for core in cores:
        pair("pad1", core.fc)
    for name in [core.afts for core in cores] + ["s2_afts"]:
        pair("pad1", name)
    for core in cores:
        pair(core.fc, core.gnc, shared=True)
        for name in core.engines + core.fins + [core.mech, "s2_fc"]:
            pair(core.fc, name)
        if deep:
            for name in (core.mon, core.pwr, core.rec):
                pair(core.fc, name)
            for name in core.engines:
                pair(name, core.mon)
            pair(core.mon, core.rec)
            pair(core.pwr, core.rec)
            pair(core.pwr, "bms", shared=True)
    pair("s2_fc", "s2_gnc", shared=True)
    for name in vacuums + ["s2_mech"]:
        pair("s2_fc", name)

    for index, kind in enumerate(kinds):
        services.append(f"  - {{ name: cmd_{kind}, address: 239.255.{60 + index // 250}.{1 + index % 250}, port: {27401 + index} }}")
    (out / "svc/services_svc.yaml").write_text(lines("services:", services))


def write_manifest(out, cores, vacuums, deep):
    """The vehicle: every node it has, and what each is told apart by."""
    nodes = ["  - { node: pad, name: pad1 }"]
    for core in cores:
        nodes += [f"  - {{ node: {core.kinds['boost_fc']}, name: {core.fc} }}", f"  - {{ node: {core.kinds['boost_gnc']}, name: {core.gnc} }}"]
        for index, engine in enumerate(core.engines):
            if index < 3:
                nodes += [
                    f"  - node: {core.kinds['merlin']}",
                    f"    name: {engine}",
                    "    overrides:",
                    "      RunCommand:",
                    f"        In: {core.fc}.flight.engines.{'center' if index == 0 else 'inner'}",
                ]
            else:
                nodes.append(f"  - {{ node: {core.kinds['merlin']}, name: {engine} }}")
        nodes += [f"  - {{ node: {core.kinds['fin']}, name: {name} }}" for name in core.fins]
        nodes += [f"  - {{ node: {core.kinds['boost_mech']}, name: {core.mech} }}", f"  - {{ node: afts, name: {core.afts} }}"]
        if deep:
            nodes += [f"  - {{ node: {core.kinds[kind]}, name: {name} }}" for kind, name in (("boost_mon", core.mon), ("boost_pwr", core.pwr), ("boost_rec", core.rec))]
    nodes += ["  - { node: upper_fc, name: s2_fc }", "  - { node: upper_gnc, name: s2_gnc }"]
    nodes += [f"  - {{ node: merlin_vac, name: {name} }}" for name in vacuums]
    nodes += [
        "  - { node: upper_mech, name: s2_mech }",
        "  - node: afts",
        "    name: s2_afts",
        "    overrides:",
        "      Clear:",
        "        Threshold: 4000.0",
        "  - { node: sim, name: sim1 }",
    ]
    (out / "falcon9_manifest.yaml").write_text(lines("vehicle: falcon9", "nodes:", nodes))


def main():
    parser = argparse.ArgumentParser(description="Writes the model of a rocket of several booster cores from the two-stage one.")
    parser.add_argument("seed", type=Path)
    parser.add_argument("out", type=Path)
    parser.add_argument("--cores", type=int, default=3)
    parser.add_argument("--flat", action="store_true", help="leave out each core's monitor, power controller and recorder")
    parser.add_argument("--engine-period", default="50_000_000", help="how often an engine sends to its monitor")
    parser.add_argument("--task-period", default="20_000_000", help="the period the battery's task says it has")
    arguments = parser.parse_args()

    deep = not arguments.flat
    seed = arguments.seed
    if deep:
        # The two-stage rocket with the three further computers on its booster is what each core is made from.
        seed = Path(tempfile.mkdtemp()) / "src_falcon"
        shutil.copytree(arguments.seed, seed)
        depth.apply(seed, arguments.engine_period, arguments.task_period)
        CORE_KINDS.extend(depth.KINDS)
        CORE_SHARES.extend(depth.SHARES)

    cores = [Core(letter) for letter in "abcdefghijklmnopqrstuvwxyz"[:arguments.cores]]
    vacuums = [f"mvac{index}" for index in range(1, len(cores) + 1)]
    out = arguments.out
    if out.exists():
        shutil.rmtree(out)
    shutil.copytree(seed, out)

    stamp_cores(seed, out, cores)
    write_pad(out, cores, vacuums)
    write_upper(out, cores, vacuums)
    sim.write(out, cores, vacuums)
    kinds = ["pad"] + [core.kinds[kind] for core in cores for kind in CORE_KINDS] + ["afts", "upper_fc", "upper_gnc", "merlin_vac", "upper_mech"]
    write_services(out, cores, vacuums, kinds, deep)
    write_manifest(out, cores, vacuums, deep)
    if deep:
        shutil.rmtree(seed.parent)
    print(f"{len(cores)} cores: {6 + (19 if deep else 16) * len(cores)} nodes")


if __name__ == "__main__":
    main()
