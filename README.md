# Blackboard

A blackboard is a program's state as named, typed values, a device each, which its parts read and write by name. This
one comes two ways: [`src/core_rt`](src/core_rt), where devices are added as the program runs, and
[`src/core_s`](src/core_s), where the set of devices is fixed as the program compiles and a name that isn't there
does not compile. On the static one runs a whole vehicle: its nodes described in YAML, Control's model unchanged, and
[`tools/gen`](tools/gen) turns each node into one program. The generator checks little. The compiler does, so a
misspelt device or two nodes disagreeing on a type fails the build. Every frame is Control's, so a node built here
and a node built by Control fly together.

## Overview

```mermaid
flowchart LR
  manifest["vehicle manifest<br>*_manifest.yaml"] --> gen(["tools/gen<br>vehicle2cpp.py"])
  node["nodes<br>*_node.yaml"] --> gen
  rest["blocks, machines, alarms,<br>shares, telemetry, commands"] --> gen
  gen -- "a .cpp per node,<br>tokens per block" --> build["compiler"]
  code["block code<br>*.h"] --> build
  core["src/core, src/core_s"] --> build
  build --> pad1["pad1"] & s1["s1_fc, s1_gnc,<br>m1 to m9, fin1, fin2,<br>s1_mech, s1_afts"] & s2["s2_fc, s2_gnc, mvac,<br>s2_mech, s2_afts"] & sim1["sim1"]
```

```
./test.sh                               # the tests of both blackboards
./demo.sh                               # generate, build and fly the small rocket: arm it, launch it, check the flight
./falcon.sh                             # generate, build and fly the Falcon 9: start the countdown, check the flight
./stress.sh                             # grow the Falcon 9 to twelve booster cores, 234 nodes, and fly that
python3 tools/listen.py build/falcon/gen/vehicle.json m1 merlin_telemetry    # read one node's telemetry off the wire
python3 tools/command.py build/falcon/gen/vehicle.json pad1 cmd.start=true   # command a node as an operator
```

The build needs g++ or clang++ with C++20. The generator and the tools need Python 3 with PyYAML. It runs on Linux.

## The two vehicles

Two vehicles are modelled here, each in its own folder, generated and built into a folder of its own:
`build/<name>/gen` and `build/<name>/exe/<node>`. They share the blackboard, [src/core_s/](src/core_s), and what
touches the system, [src/core/](src/core). Their YAML is Control's, file for file.

[src_demo/](src_demo), `./demo.sh`, is a small rocket of six nodes: the flight computer `fc1` with its control task,
its guidance `fc_gnc1`, the pyro board `pyro1`, two gimbal motors and the pad. It is the shortest whole example, and
the one with a task, a radio link, and blocks a phase switches on and off.

[src_falcon/](src_falcon), `./falcon.sh`, is a Falcon 9, scaled so the whole mission flies in about a minute and a
half: twenty-two nodes, each its own program, talking over UDP on the loopback and, between a stage's flight computer
and its guidance, over shared memory. The examples on this page and in [docs/](docs) are from it.

| Node | Physical nodes | What it does |
|---|---|---|
| `pad` | `pad1` | counts down, starts the engines, releases the hold-down clamps |
| `boost_fc` | `s1_fc` | sequences stage 1 from the pad to landed |
| `boost_gnc` | `s1_gnc` | stage 1's navigation, guidance and control, beside `s1_fc` on one computer |
| `merlin` | `m1` to `m9` | an engine controller each: start, run, shut down |
| `fin` | `fin1`, `fin2` | a grid fin controller each, two fins apiece |
| `boost_mech` | `s1_mech` | stage separation and the landing legs |
| `upper_fc` | `s2_fc` | sequences stage 2 to engine cutoff |
| `upper_gnc` | `s2_gnc` | stage 2's navigation, guidance and control, beside `s2_fc` |
| `merlin_vac` | `mvac` | stage 2's engine controller |
| `upper_mech` | `s2_mech` | fairing separation |
| `afts` | `s1_afts`, `s2_afts` | a flight termination system per stage |
| `sim` | `sim1` | the physics of both stages, reached only through each node's board |

```
$ ./falcon.sh
...
[s1_fc] s1_fc T+  7.11 flight: Ascent
[s1_fc] s1_fc T+ 30.04 flight: Meco
[s1_fc] s1_fc T+ 31.07 flight: Flip
[s1_fc] s1_fc T+ 76.90 flight: EntryBurn
[s1_fc] s1_fc T+ 79.57 flight: Descent
[s1_fc] s1_fc T+ 92.32 flight: LandingBurn
[s1_fc] s1_fc T+ 99.61 flight: Landed
...
[s2_fc] s2_fc T+ 33.08 flight: Burn
[s2_fc] s2_fc T+ 89.28 flight: Orbit

== checks
ok      pad1 counted down and let the rocket go
ok      s1_fc flew the booster up, back and down
ok      s2_fc flew the upper stage to orbit
ok      m1, the center engine, burned three times: ascent, entry and landing
...
ok      the booster landed: 2.18 m/s down, 0.20 m/s across, 0.22 degrees of tilt, 17615.56 m downrange, 574.16 kg left
ok      the upper stage is in orbit: 1306.36 m/s at 4556.71 m, 212.29 kg left
falcon passed
```

`./stress.sh` flies the same rocket grown about ten times over, to see what holds. [tools/stress/grow.py](tools/stress/grow.py)
writes the model into `build/stress/src_falcon` from `src_falcon`: the booster again for each of twelve cores, an
upper-stage engine for each, and three more computers a core, which bring what the Falcon 9 has none of: nodes at 20,
50 and 100 ms beside the 10 ms ones, a task, arrays in shares, and frames with a phase or a gate. That is 234 nodes,
each its own program; every core must land and the upper stage reach orbit. `./stress.sh 2` grows it to two cores.
The sim's blackboard holds every core, and g++ gives up on StaticBlackboard's check that no two keys share a name
near 1,850 devices: fourteen cores build, and more need `CXXFLAGS=-fconstexpr-ops-limit=1000000000`.

## Invoking vehicle2cpp

`vehicle2cpp.py` reads a vehicle's manifest and everything the manifest reaches, each file at the path its kind and
name fix. `demo.sh` and `falcon.sh` run it before they build.

```
python3 tools/gen/vehicle2cpp.py src_falcon/falcon9_manifest.yaml build/falcon/gen --namespace falcon
```

| Argument | Meaning |
|---|---|
| the manifest | the vehicle to generate |
| the output directory | where the generated code goes |
| `--namespace` | what Control builds the vehicle under, which names its shared memory; `demo` when left out |

| Writes | What |
|---|---|
| `<node>.cpp` | every physical node, a source each: its blackboard, each entry of its dispatch, its tasks and its `main` |
| `blocks/`, `nodes/<node>/blocks/` | a block's tokens, at the block's file's own place in the model: `blocks/Pid_block.yaml` is `blocks/Pid_tokens.h` |
| `constants.h`, `enums.h`, `services.h` | the vehicle's constants, its machines' states, commands and phases, and where each service's frames go |
| `vehicle.json` | each node's devices with their types, where its commands arrive, and each frame's layout, for the tools |
| `report.txt` | what of the model has no equivalent here |

### One converter per kind of file

There is one Python file in `tools/gen/` for each kind of YAML file, named for the file and what it becomes, and
`vehicle2cpp.py` calls them.

| File | Converter | Becomes |
|---|---|---|
| `<vehicle>_manifest.yaml` | `vehicle2cpp.py` | the vehicle: everything below |
| `<node>_node.yaml` | `node2cpp.py` | `<node>.cpp`, one for each physical node |
| `<name>_task.yaml` | `task2cpp.py` | a namespace in its node's program |
| `<Name>_block.yaml` | `block2h.py` | `<Name>_tokens.h`, which the block's header includes |
| `<name>_share.yaml` | `share2cpp.py` | the frame's spec, and a sender or a receiver, in each node that has an end |
| `<name>_telem.yaml` | `telem2cpp.py` | the frame's spec and a sender, in each node that sends it |
| `<node>_alarms.yaml` | `alarms2cpp.py` | the node's alarms and their devices |
| `<node>_commands.yaml` | `commands2cpp.py` | the node's command receiver and the devices it takes |
| `<name>_sm.yaml` | `sm2cpp.py` | `enums.h`, and in the node the machine's tables |
| `<name>_const.yaml` | `const2h.py` | `constants.h` |
| `services_svc.yaml` | `svc2h.py` | `services.h` |

It assembles and translates. It gathers the devices a node's entries write, which become the node's blackboard, and
writes each entry as a template given the names, types and values the model's files give. Whether those fit together
is for the compiler to say: every class a node is built from refuses, with a `static_assert`, a device that isn't on
the blackboard or isn't the type it is used as. The generator stops for what it can't read, such as a file that
isn't there, and for the few mistakes the compiler would pass: a device two entries write, an override that names no
block, a `Cycle` block in a task.

## Model

A node's files sit in `nodes/<node>/<kind>/`, and what several nodes share in `blocks/`, `share/`, `sm/`, `svc/` and
`imports/`. The model is Control's, and so are these files.

```yaml
# svc/services_svc.yaml
services:
  - { name: telem_general, address: 239.255.47.2, port: 27201, limit: show }
  - { name: s1_fc_to_m1, address: 239.255.48.7, port: 27307 }   # every share from s1_fc to m1, named for the two
  - { name: cmd_pad, address: 239.255.49.1, port: 27401 }
  - { name: s1_fc_to_s1_gnc, shared: true }   # shared memory, between two programs on one computer

# blocks/Pid_block.yaml: a recipe, its ports by its own names, which any node may instance
name: Pid
params:
  - { name: Kp, type: f32 }
  - { name: Ki, type: f32, default: 0 }
  - { name: Kd, type: f32 }
  - { name: Limit, type: f32 }
  - { name: Period, type: i64 }
inputs:
  - { name: Active, type: bool }
  - { name: Setpoint, type: f32 }
  - { name: Measurement, type: f32 }
  - { name: Rate, type: f32 }
outputs:
  - { name: Command, type: f32 }
state:
  - { name: Integral, type: f32 }

# nodes/boost_gnc/boost_gnc_node.yaml: what the node has, and its dispatch: every block it runs each cycle, in order
name: boost_gnc
imports:
  - falcon_const
period: 10_000_000
dispatch:
  - block: Cycle
    bind:
      Period: period
  - commands: boost_gnc_commands
  - share_rx: { node: s1_fc, share: boost_fc_to_gnc }
  - block: GncRead
  - block: BoostGuide
  - block: Pid
    name: GimbalPid
    bind:
      Kp: GimbalKp
      Kd: GimbalKd
      Limit: GimbalLimit
      Period: period
      Active: guide.burn
      Setpoint: guide.pitch
      Measurement: nav.pitch
      Rate: nav.rate
      Command: ctrl.gimbal
  - block: GncWrite
    bind:
      Rcs: ctrl.rcs
  - share_tx: { node: s1_fc, share: boost_gnc_to_fc }
  - telemetry: boost_gnc_telemetry

# imports/falcon_const.yaml and imports/units_type.yaml: a value named once, and a type of the model's
constants:
  GimbalKp: 0.7

types:
  meters: f32

# nodes/merlin/telem/merlin_telemetry_telem.yaml: every 100 ms, each device by its name and type
name: merlin_telemetry
imports:
  - services_svc
  - falcon_const
  - merlin_node
period: TelemetryPeriod
service: telem_general
devices:
  - { name: engine.current_state, type: merlin.engine_State }
  - { name: chamber.pressure, type: f32 }

# share/boost_fc_to_gnc_share.yaml: from s1_fc to s1_gnc, on s1_fc_to_s1_gnc, through a triple buffer, every 10 ms
name: boost_fc_to_gnc
period: 10_000_000
devices:
  - { name: flight.enabled.ascent, type: bool }
  - { name: flight.enabled.landing, type: bool }

# share/merlin_to_boost_share.yaml: every 10 ms, from each merlin to s1_fc, on the service named for the two, m1_to_s1_fc
name: merlin_to_boost
imports:
  - merlin_node
period: 10_000_000
devices:
  - { name: engine.current_state, type: merlin.engine_State }
  - { name: chamber.pressure, type: f32 }

# nodes/pad/commands/pad_commands.yaml: what the operator sets on the pad, and the service they arrive on
name: pad_commands
imports:
  - services_svc
service: cmd_pad
commands:
  - { name: cmd.start, type: bool }

# nodes/afts/alarms/afts_alarms.yaml: a bool per alarm, true while its conditions hold
name: afts_alarms
alarms:
  - name: falling
    when_all:
      - { value1: nav.climb, op: lt, value2: FallRate, persistence: 20 }

# falcon9_manifest.yaml: the physical nodes, each a node and its own name
vehicle: falcon9
nodes:
  - { node: boost_fc, name: s1_fc }
  - { node: boost_gnc, name: s1_gnc }
  - { node: merlin, name: m4 }
```

### The blackboard

A node's state is one static blackboard. Its keys are the node's devices, each a name and a type, and they are its
template arguments, so the set is fixed as the node compiles and the blackboard holds one value for each and nothing
else. A device is read and written by its name, which is resolved then, or by the hash of its name, which is how a
command finds it as the node runs:

```cpp
// build/falcon/gen/m1.cpp
struct State : StaticBlackboard<
	static_key_t<"CycleTime", int64_t>,
	// ...
	static_key_t<"cmd.run", bool>,
	static_key_t<"chamber.pressure", float>,
	// ...
{
};

static constinit State state;
```

```cpp
const nano_t time = state.get<"CycleTime">();      // by name: a name that isn't a key does not compile
state.set<bool>(blackboard_id("cmd.run"), true);   // by hash: false when no bool has that hash
```

### A block

A block is the only hand-written code, one class in `blocks/Pid.h` beside its file, written once however many
instances run it. It includes the tokens the generator writes from its file, one named for each param and port, and
gives the blackboard a token between brackets to read or write the device behind it. An input can only be read:
writing to one does not compile. A param is a constant where it compiles:

```cpp
// blocks/Pid.h
class Pid
{
	#include "blocks/Pid_tokens.h"

public:
	// ...
	void dispatch(const nano_t time)
	{
		T_Blackboard& b = *blackboard;
		if (!b[Active])
		{
			b[Integral] = 0.0f;
			b[Command] = 0.0f;
			return;
		}

		const float error = b[Setpoint] - b[Measurement];
		float command = Kp * error - Kd * b[Rate];
		if constexpr (Ki != 0.0f)
		{
			const float integral = b[Integral] + error * (static_cast<float>(Period) / 1000000000);
			b[Integral] = integral;
			command += Ki * integral;
		}

		b[Command] = std::clamp(command, -Limit, Limit);
	}
	// ...
};
```

Each instance's ports are bound to the node's devices as the node compiles, in four structs the generator fills in
from the entry's binds, and the instance is the block's class made of them. A binding is a device's name in a type,
so it takes no memory:

```cpp
// build/falcon/gen/s1_gnc.cpp
struct GimbalPid_params_t
{
	static constexpr float Kp = float{Constant::GimbalKp};
	// ...
};
struct GimbalPid_input_t
{
	static constexpr static_port_t<const bool, "guide.burn"> Active = {};
	static constexpr static_port_t<const float, "guide.pitch"> Setpoint = {};
	static constexpr static_port_t<const float, "nav.pitch"> Measurement = {};
	static constexpr static_port_t<const float, "nav.rate"> Rate = {};
};
struct GimbalPid_output_t
{
	static constexpr static_port_t<float, "ctrl.gimbal_ctrl"> Command = {};
};
struct GimbalPid_state_t
{
	static constexpr static_port_t<float, "GimbalPid.Integral"> Integral = {};
};
static Block::Pid<State, GimbalPid_params_t, GimbalPid_input_t, GimbalPid_output_t, GimbalPid_state_t> block_GimbalPid;
```

### A node's cycle

A node's generated `main` follows its dispatch list, one call per entry. Every entry, generated or hand-written, has
the same shape, an object with `init` and `dispatch`, and reaches the node's devices only by the names it was bound
to. A `Mux` after an entry lets the operator override what it wrote, and a block a machine's phase names runs only
while that phase is on:

```cpp
// build/falcon/gen/m1.cpp
while (true)
{
	block_Cycle.dispatch(0);
	// ...
	const nano_t time = state.get<"CycleTime">();
	commands.dispatch(time);
	if (static_schedule_t<period, 10'000'000, 0>::due(time))
		rx_s1_fc_boost_to_merlin.dispatch(time);
	machine_engine.dispatch(time);
	watch_engine.dispatch(time);
	mux_engine_ready.dispatch(time);
	mux_engine_valve.dispatch(time);
	mux_engine_igniter.dispatch(time);
	block_EngineRead.dispatch(time);
	mux_chamber_pressure.dispatch(time);
	// ...
	block_EngineWrite.dispatch(time);
	if (static_schedule_t<period, 10'000'000, 0>::due(time))
		tx_s1_fc_merlin_to_boost.dispatch(time);
	if (static_schedule_t<period, TelemetryPeriod, 0>::due(time))
		telem_merlin_telemetry.dispatch(time);
}
```

Commands, shares, telemetry, alarms and machines are each one class of `src/core_s`, and a node's entry is an object
of it whose template arguments are the devices it uses:

```cpp
static StaticCmdReceiver<State, "rx.commands.valid", "rx.commands.invalid", "rx.rejected"> commands;

static StaticStateMachine<State, "engine.current_state", "engine.previous_state", "engine.pending", "engine.tick", "engine.state_entry_time"> machine_engine;
```

### Two programs on one computer

A stage's flight computer and its guidance are two nodes, so two programs, on the two cores of one computer. Their
shares go on a `shared: true` service: a triple buffer in memory both programs map, with no socket. A share's sender
and receiver are the same classes either way, given the name of the memory where another share is given an endpoint.
Each end opens the buffer by the service's name, and the receiver takes the newest frame whenever it runs:

```cpp
// build/falcon/gen/services.h
inline constexpr char s1_fc_to_s1_gnc[] = "falcon.s1_fc_to_s1_gnc";

// build/falcon/gen/s1_gnc.cpp
ok = ok && rx_s1_fc_boost_fc_to_gnc.init(state, Service::s1_fc_to_s1_gnc, spec_s1_fc_boost_fc_to_gnc, 10'000'000);

// src/core/ShareLink.cpp
ShareLink::taken_t ShareLink::Receiver::take(uint8_t* const buffer)
{
	//Only the newest frame waits in shared memory. It is the share's unless another build of the sender wrote it.
	if (shared.is_open())
	{
		if (!shared.take())
			return { nullptr, 0, 0 };

		if (!share_header_t::matches(shared.front(), spec))
			return { nullptr, 0, 1 };

		return { shared.front(), share_header_t::stamp(shared.front()), 0 };
	}
	// ...
}
```

### Boards and the sim

A node reaches its hardware through its board, a header its read and write blocks call. On Linux every board
exchanges datagrams with the `sim` node, whose own board is the other end of all of them, so the simulated rocket is
reached only by board reads and writes:

```cpp
// blocks/engine/EngineRead.h
void dispatch(const nano_t time)
{
	T_Blackboard& b = *blackboard;
	EngineBoard::inputs_t read;
	if (!EngineBoard::read(read))
		return;

	b[chamber_pressure] = read.pressure;
	b[gimbal_position] = read.gimbal;
}

// boards/Engine.h
inline bool read(inputs_t& in)
{
	return SimLink::receive(in);
}
```

### Telemetry

A telemetry is in each node that sends it as two things. The first is the frame's spec: the sender's name, the MD5
of its schema and the schema's text, compressed, which goes out a piece in each frame:

```cpp
// build/falcon/gen/m1.cpp
//merlin_telemetry from m1: 165 bytes, e:[Off|Startup|Running|Shutdown|Fault]:merlin.engine_State;merlin.engine_State:engine.current_state;f32:chamber.pressure;...
static constexpr uint8_t schema_m1_merlin_telemetry[] = { /* the schema text, compressed */ };
static constexpr share_spec_t spec_m1_merlin_telemetry = { "m1", { 0xe3, 0x13, 0xb1, 0xd7, /* ... */ }, schema_m1_merlin_telemetry, 18 };
```

The second is the sender, with the devices it carries as its template arguments, each of which must be on the
blackboard as that type. It packs the frame on the cycles it is due:

```cpp
//telemetry: merlin_telemetry
static StaticShareSender<State,
	static_key_t<"engine.current_state", uint32_t>,
	static_key_t<"chamber.pressure", float>,
	static_key_t<"chamber.pressure_ctrl", float>,
	// ...
	static_key_t<"Latency_override", bool>> telem_merlin_telemetry;

// src/core_s/StaticShareSender.h
void dispatch(const nano_t time)
{
	// ...
	uint8_t buffer[frame_size];
	uint8_t* const frame = link.begin(buffer, time);
	size_t length = share_header_t::size;
	((length += pack<Devices>(frame + length)), ...);
	link.send(frame, length);
}
```

A share is the same frame with a receiver in the model, which unpacks it into its own devices and keeps a receipt:

```cpp
// build/falcon/gen/s1_fc.cpp
static StaticShareReceiver<State,
	static_receipt_t<"rx.m1.merlin_to_boost.count", "rx.m1.merlin_to_boost.time", "rx.m1.merlin_to_boost.stamp", "rx.m1.merlin_to_boost.connected", "rx.rejected">,
	static_key_t<"m1.engine.current_state", uint32_t>,
	static_key_t<"m1.chamber.pressure", float>,
	static_key_t<"m1.engine.ready", bool>,
	static_key_t<"m1.chamber.ok", bool>> rx_m1_merlin_to_boost;
```

See [docs/](docs) for a page on each part: the [vehicle](docs/Vehicle.md), a [node](docs/Node.md),
[blocks](docs/Blocks.md), [commanding](docs/Commanding.md), [shares](docs/Share.md),
[telemetry](docs/Telemetry.md), [state machines](docs/StateMachine.md), [alarms](docs/Alarms.md) and the
[platform and boards](docs/Platform.md).

## Layout

| | |
|---|---|
| [docs/](docs) | a page per part of the model: what it does, in what order, and the YAML and generated C++ |
| [src/core_s/](src/core_s) | the static blackboard, and the classes a node is built from: ports and tokens, the share sender and receiver, the command receiver, alarms, the state machine and what prints their changes |
| [src/core_rt/](src/core_rt) | the runtime blackboard, where devices are added as the program runs, with alarms, shares and a command receiver of its own, which read their lists from text files |
| [src/core/](src/core) | what both use: the CRC that hashes a name, packing, the frame header and type codes; and what touches the system: the clock, UDP, the shared-memory triple buffer and the link a share travels by |
| [src/test/](src/test) | the tests of both blackboards |
| [src_demo/](src_demo) | the small rocket: its model and blocks, laid out as `src_falcon` is |
| [src_falcon/](src_falcon) | the Falcon 9: its manifest, services, `imports/`, shared `share/`, `sm/` and `blocks/`, each block's code beside its file |
| [src_falcon/nodes/](src_falcon/nodes) | a folder per node: its node file, and its own blocks, with their code, commands, alarms, machines and telemetry |
| [src_falcon/boards/](src_falcon/boards) | each kind of board, what its node reads and drives, and the link every one of them has to the sim |
| [tools/gen/](tools/gen) | the generator, in Python: a converter per kind of YAML file, `node2cpp.py` and `vehicle2cpp.py` |
| [tools/](tools) | `command.py` and `listen.py` |
| [tools/stress/](tools/stress) | what grows the Falcon 9 for `stress.sh`: `grow.py` makes the booster again for each core, `depth.py` adds each core's three computers, `sim.py` and `over/` make the sim fly them all |
| [test.sh](test.sh), [demo.sh](demo.sh), [falcon.sh](falcon.sh), [stress.sh](stress.sh) | the tests, and each vehicle's build and flight: the generator first, then an exe per node the manifest lists, into `build/<name>/exe` |
