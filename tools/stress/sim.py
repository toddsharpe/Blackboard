"""The sim of a rocket of several booster cores: its board, its blocks' ports and its telemetry."""

import re
import shutil
from pathlib import Path

OVER = Path(__file__).parent / "over"
CORE_STATE = [("x", "f64"), ("z", "f64"), ("vx", "f64"), ("vz", "f64"), ("pitch", "f64"), ("rate", "f64"), ("accel", "f32"), ("q", "f32")]


def swap(text, old, new):
    assert text.count(old) == 1, old
    return text.replace(old, new)


def names(values):
    return ", ".join(f'"{value}"' for value in values)


def write_board(out, cores, vacuums):
    """The sim's board: a board for every other node's, by that node's name."""
    path = out / "boards/Sim.h"
    text = path.read_text()
    text = swap(text, "\tinline constexpr int engines = 10;\n\tinline constexpr int fins = 2;\n\tinline constexpr int stages = 2;\n", (
        f"\t//The booster cores, each with nine engines and two boards of fins, and the upper stage with an engine a core.\n"
        f"\tinline constexpr int cores = {len(cores)};\n"
        "\tinline constexpr int merlins_per_core = 9;\n"
        "\tinline constexpr int merlins = cores * merlins_per_core;\n"
        "\tinline constexpr int engines = merlins + cores;\n"
        "\tinline constexpr int fins = 2 * cores;\n"
        "\tinline constexpr int stages = cores + 1;\n"))
    text = text.replace("\t\tBoostMechBoard::outputs_t boost_mech;\n", "\t\tBoostMechBoard::outputs_t boost_mech[cores];\n")
    text = text.replace("\t\tBoostMechBoard::inputs_t boost_mech;\n", "\t\tBoostMechBoard::inputs_t boost_mech[cores];\n")
    text = swap(text, "\tinline constexpr int boards = engines + fins + stages + 1 + 1 + stages + 1;\n", "\tinline constexpr int boards = engines + fins + stages + cores + 1 + stages + 1;\n")

    start = text.index("\t\tstatic constexpr const char* engine_names[engines]")
    end = text.index("\t\tint board = 0;")
    tables = (
        f"\t\tstatic constexpr const char* engine_names[engines] = {{ {names([engine for core in cores for engine in core.engines] + vacuums)} }};\n"
        f"\t\tstatic constexpr const char* fin_names[fins] = {{ {names([fin for core in cores for fin in core.fins])} }};\n"
        f"\t\tstatic constexpr const char* gnc_names[stages] = {{ {names([core.gnc for core in cores] + ['s2_gnc'])} }};\n"
        f"\t\tstatic constexpr const char* mech_names[cores] = {{ {names([core.mech for core in cores])} }};\n"
        f"\t\tstatic constexpr const char* afts_names[stages] = {{ {names([core.afts for core in cores] + ['s2_afts'])} }};\n\n")
    text = text[:start] + tables + text[end:]
    text = swap(text, '\t\tvisit(board++, "s1_mech", in.boost_mech, out.boost_mech);\n', "\t\tfor (int i = 0; i < cores; i++)\n\t\t\tvisit(board++, mech_names[i], in.boost_mech[i], out.boost_mech[i]);\n")
    path.write_text(text)


def resize(text, sizes):
    """A block's ports, with each array as long as the rocket now needs."""
    def port(found):
        name, type_text = found.group(1), found.group(2)
        if name in sizes:
            base = re.sub(r"\[\d+\]$", "", type_text.strip('"'))
            return f'{{ name: {name}, type: "{base}[{sizes[name]}]"'
        return found.group(0)
    return re.sub(r"\{ name: ([\w.]+), type: ([^,}]+?)(?=[,} ])", port, text)


def core_ports(prev=False):
    return [f'  - {{ name: core.{name}, type: "{type_text}[CORES]"{", prev: true" if prev else ""} }}' for name, type_text in CORE_STATE]


def write_blocks(out, cores):
    """The sim's blocks' ports: an element for each engine, each fin, each core."""
    count = len(cores)
    engines, fin_boards, fins, stages = 10 * count, 2 * count, 4 * count, count + 1
    sizes = {
        "act.engine.valve": engines, "act.engine.igniter": engines, "act.engine.throttle": engines, "act.engine.gimbal": engines,
        "engine.thrust": engines, "engine.flow": engines, "engine.gimbal": engines, "engine.lit": engines, "Timer": engines,
        "act.fin.deploy": fin_boards, "fin.deployed": fin_boards, "FinTimer": fin_boards, "act.fin.angle": fins, "fin.angle": fins,
        "act.rcs": stages, "act.destruct": stages,
        "act.separate": count, "act.legs": count, "legs.down": count, "LegTimer": count,
        "touchdown.speed": count, "touchdown.drift": count, "touchdown.tilt": count,
    }
    blocks = out / "nodes/sim/blocks"

    def core_lines(names_types, prev=False):
        return "".join(f'  - {{ name: core.{name}, type: "{type_text}[{count}]"{", prev: true" if prev else ""} }}\n' for name, type_text in names_types)

    for name in ("SimRead", "Actuators", "Engines", "Vehicle", "SimWrite"):
        path = blocks / f"{name}_block.yaml"
        text = path.read_text()
        if name == "Engines":
            text = swap(text, "  - { name: s1.prop, type: f64, prev: true }\n", core_lines([("prop", "f64")], prev=True))
            text = swap(text, "  - { name: s1.destroyed, type: bool, prev: true }\n", core_lines([("destroyed", "bool")], prev=True))
        if name == "Vehicle":
            start = text.index("  - { name: s1.x, type: f64 }\n")
            end = text.index("  - { name: s2.x, type: f64 }\n")
            text = text[:start] + core_lines(CORE_STATE + [("prop", "f64"), ("destroyed", "bool"), ("landed", "bool"), ("crashed", "bool"), ("maxq", "f32")]) + text[end:]
            text = swap(text, "  - { name: s1.maxq, type: f32 }\n", "")
        if name == "SimWrite":
            start = text.index("  - { name: s1.x, type: f64 }\n")
            end = text.index("  - { name: s2.x, type: f64 }\n")
            text = text[:start] + core_lines([entry for entry in CORE_STATE if entry[0] != "q"] + [("prop", "f64"), ("landed", "bool")]) + text[end:]
            text = swap(text, "  - { name: flag.landed, type: bool }\n", "")
        for port in ("act.separate", "act.legs", "legs.down", "LegTimer", "touchdown.speed", "touchdown.drift", "touchdown.tilt"):
            text = re.sub(rf"\{{ name: {re.escape(port)}, type: (\w+) \}}", rf'{{ name: {port}, type: "\1[1]" }}', text)
        assert "s1." not in text, name
        path.write_text(resize(text, sizes))


def write_telemetry(out, cores):
    """The sim's telemetry: where every core and the upper stage are, and what became of each."""
    count = len(cores)
    path = out / "nodes/sim/telem/sim_telemetry_telem.yaml"
    grown = []
    for line in path.read_text().splitlines():
        found = re.match(r"  - \{ name: s1\.(\w+), type: (\w+) \}", line)
        if found:
            grown.append(f'  - {{ name: core.{found.group(1)}, type: "{found.group(2)}[{count}]" }}')
            if found.group(1) == "destroyed":
                grown += [f'  - {{ name: core.landed, type: "bool[{count}]" }}', f'  - {{ name: core.crashed, type: "bool[{count}]" }}']
            continue
        grown.append(line)
    sizes = {
        "engine.thrust": 10 * count, "engine.gimbal": 10 * count, "fin.angle": 4 * count, "act.rcs": count + 1,
        "touchdown.speed": count, "touchdown.drift": count, "touchdown.tilt": count, "legs.down": count,
    }
    text = "\n".join(grown) + "\n"
    for port in ("legs.down", "touchdown.speed", "touchdown.drift", "touchdown.tilt"):
        text = re.sub(rf"\{{ name: {re.escape(port)}, type: (\w+) \}}", rf'{{ name: {port}, type: "\1[1]" }}', text)
    assert "s1." not in text
    path.write_text(resize(text, sizes))


def write(out, cores, vacuums):
    shutil.copytree(OVER, out, dirs_exist_ok=True)
    write_board(out, cores, vacuums)
    write_blocks(out, cores)
    write_telemetry(out, cores)
