# Vehicle

## Overview

A vehicle is the whole model: every physical node, the services their frames travel on, and the constants and types they share. One file, the manifest, lists the physical nodes, and everything else is found from it. `tools/gen/vehicle2cpp.py` reads the manifest and writes one C++ program for every node, each on a static blackboard. The build then compiles one executable per node, and it is the compiler that checks the vehicle: a misspelt device or two nodes disagreeing on a type fails there.

## Details

### Files

The model is Control's, and the files here are Control's own, unchanged. Each kind of file has a fixed name and a fixed place, so a file is found by its kind and name alone.

| Kind | File | Folder |
|---|---|---|
| manifest | `<vehicle>_manifest.yaml` | the model's root |
| node | `<node>_node.yaml` | `nodes/<node>/` |
| task | `<name>_task.yaml` | `nodes/<node>/task/` |
| block | `<Name>_block.yaml` | `blocks/`, in any subfolder |
| state machine | `<name>_sm.yaml` | `sm/` |
| telemetry | `<name>_telem.yaml` | `telem/` |
| share | `<name>_share.yaml` | `share/` |
| commands | `<node>_commands.yaml` | `commands/` |
| alarms | `<node>_alarms.yaml` | `alarms/` |
| services | `services_svc.yaml` | `svc/` |
| constants, types | `<name>_const.yaml`, `<name>_type.yaml` | `imports/` |

Each folder but `svc/` and `imports/` exists in two places: under a node, `nodes/<node>/<folder>/`, for what is that node's own, and at the model's root for what nodes share. The node's own folder is searched first, then the shared one.

### Physical nodes

A node file describes a kind of node. The manifest lists each physical node of that kind by its own name, at most seven characters because every frame carries it. Nine engines are nine entries of the node `merlin`.

Each physical node gets a program of its own, one source file: `m1.cpp` and `m2.cpp` each hold their own blackboard and their own dispatch. An `overrides:` entry changes what one physical node binds to a block's ports and params; here the centre engine and the two beside it each take a different run command, and stage 2's flight termination system a different altitude.

### Services

A service is where frames travel: an address and port, or shared memory.

- A share goes on the service named for its two ends, `<sender>_to_<receiver>`, with `_<link>` added when the share names a link.
- Telemetry and commands name their service in their own file.
- `shared: true` is memory that two programs on one computer both map, with no address.
- `max` and `limit` are Control's frame limit and link budget. They are not read here: nothing splits a frame or adds up a link.

### Imports

Every file in `imports/` is read, and its `constants` and `types` are the vehicle's. A file's own `imports:` list, which Control checks, is not consulted here. A constant is written into a node's program by its name, so one that no file declares is an error the compiler reports.

### What vehicle2cpp does

It assembles and translates, and leaves to the compiler whatever the compiler can say.

1. It reads the manifest: the vehicle's name and its physical nodes.
2. It reads every import, for the constants and types, and the services.
3. It reads each kind of node the manifest names, and the enums of each machine a node runs: its states, commands and phases, numbered as Control numbers them.
4. For each physical node, `node2cpp.py` gathers the devices the node's entries write, which become its blackboard, and turns each entry of the dispatch into code, by the converter of the file the entry names. A node's tasks are made the same way.
5. It writes each node's program, each block's tokens, the three headers every node includes, and a description of the vehicle for the tools.

It stops for what it can't read or write: a file that isn't there, a dispatch entry it can't read, and a share that packs its bools, which is not written here. It refuses four mistakes the compiler would pass, or could not explain:

- a device two entries of a node write, which would hold whichever wrote last: `fc1: health.motors_healthy is written by block MotorsHealthy and by block MotorsCheck`;
- an `overrides:` entry that names no block of its node, which would change nothing;
- two shares through one service, where a receiver would read the other's frames for its own: `fc1: fc_to_pad and fc_radio both go through fc1_to_pad1, and a service carries one share: name a link in one of them`;
- a `Cycle` block in a task, which has no cycle of its own.

Everything else is left to the compiler. Each class a node is built from refuses, with a `static_assert`, what doesn't fit:

| A mistake in the model | What refuses it |
|---|---|
| a share or telemetry names a device no entry writes, or as another type | `StaticShareSender: a device isn't on the blackboard as this type` |
| a block's input is bound to a device that isn't there | `StaticBlackboard: no key with this name` |
| a block's input is bound to a device of another type | `StaticBlackboard: a port is bound to a key of another type` |
| two devices' names have the same hash | `StaticBlackboard: two keys have the same name, or names with the same hash` |
| a frame bigger than a datagram | `StaticShareSender: a frame is more than a datagram carries` |
| a period that isn't a whole number of the node's cycles, the sender's or the receiver's | `StaticSchedule: a frame's period isn't a whole number of the node's cycles` |
| a step's time that isn't a whole number of cycles | `StaticStateMachine: a step's time isn't a whole number of the node's cycles` |
| an alarm compares a bool by `gt` | `StaticAlarms: a bool or an enum compares only by eq or ne` |
| a state, command, constant or service nobody declares | the compiler's own error for an undeclared name |

Some of what Control checks is not checked anywhere here: that both ends of a share list it, and that a share stands after the blocks that write it.

### One converter per kind of file

There is one Python file in `tools/gen/` for each kind of YAML file, named for the file and for what it becomes. `vehicle2cpp.py` is the one command; it calls the rest.

| File | Converter | Becomes |
|---|---|---|
| `<vehicle>_manifest.yaml` | `vehicle2cpp.py` | everything below, with `vehicle.json` and `report.txt` |
| `<node>_node.yaml` | `node2cpp.py` | `<node>.cpp`, one for each physical node: its blackboard, its entries, its `main` |
| `<name>_task.yaml` | `task2cpp.py` | a namespace in its node's program |
| `<Name>_block.yaml` | `block2h.py` | `<Name>_tokens.h`, which the block's header includes |
| `<name>_share.yaml` | `share2cpp.py` | in each node that sends or receives it: the frame's spec, and a sender or a receiver |
| `<name>_telem.yaml` | `telem2cpp.py` | in each node that sends it: the frame's spec and a sender |
| `<node>_alarms.yaml` | `alarms2cpp.py` | in the node: its alarms and their devices |
| `<node>_commands.yaml` | `commands2cpp.py` | in the node: its command receiver and the devices it takes |
| `<name>_sm.yaml` | `sm2cpp.py` | `enums.h`, and in the node the machine's tables |
| `<name>_const.yaml` | `const2h.py` | `constants.h` |
| `services_svc.yaml` | `svc2h.py` | `services.h` |
| `<name>_type.yaml` | | nothing of its own: its types are resolved wherever they are used |

`model.py` beside them holds what every converter needs: the YAML loader, how the files write names and types, and how C++ writes them. A converter cannot be run on one file alone.

## Implementation

The repository holds two vehicles, each a folder with its own manifest. `src_demo`, namespace `demo`, is a small rocket of six nodes. `src_falcon`, namespace `falcon`, which this page's examples come from, is a Falcon 9 scaled to fly in a sixth of the time: twelve kinds of node, twenty-two physical nodes. A third folder, `src_stress`, is that Falcon 9 grown to twelve booster cores, 234 physical nodes, which no script builds or flies.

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

Part of its manifest and of its services:

```yaml
# src_falcon/falcon9_manifest.yaml
vehicle: falcon9
nodes:
  - { node: pad, name: pad1 }
  - { node: boost_fc, name: s1_fc }
  - { node: boost_gnc, name: s1_gnc }
  - node: merlin
    name: m1
    overrides:
      RunCommand:
        In: s1_fc.flight.engines.center
  - { node: merlin, name: m4 }
  - node: afts
    name: s2_afts
    overrides:
      Clear:
        Threshold: 4000.0
```

```yaml
# src_falcon/svc/services_svc.yaml
services:
  - { name: telem_general, address: 239.255.47.2, port: 27201, limit: show }
  - { name: pad1_to_s1_fc, address: 239.255.48.1, port: 27301 }
  - { name: s1_fc_to_s1_gnc, shared: true }
  - { name: cmd_pad, address: 239.255.49.1, port: 27401 }
```

```yaml
# src_falcon/imports/falcon_const.yaml and units_type.yaml
constants:
  TelemetryPeriod: 100_000_000
  GimbalKp: 0.7

types:
  meters: f32
```

`./falcon.sh` runs the generator on the manifest and then compiles:

```
$ python3 tools/gen/vehicle2cpp.py src_falcon/falcon9_manifest.yaml build/falcon/gen --namespace falcon
pad1: 66 devices, 4 frames sent
s1_fc: 244 devices, 16 frames sent
s1_gnc: 112 devices, 2 frames sent
m1: 66 devices, 2 frames sent
...
sim1: 151 devices, 1 frames sent
left out: 0 things, listed in build/falcon/gen/report.txt
```

`--namespace` is what Control builds the vehicle under. It names the vehicle's shared memory, so that a node built here and one built by Control meet in the same place.

What it writes under `build/falcon/gen`:

| Path | What |
|---|---|
| `<node>.cpp` | one physical node, whole: its blackboard, each entry of its dispatch as an object with `init` and `dispatch`, its tasks, and its `main` |
| `blocks/<Name>_tokens.h`, `nodes/<node>/blocks/<Name>_tokens.h` | a block's tokens, where the block's file sits in the model |
| `constants.h` | the vehicle's constants, in the namespace `Constant` |
| `enums.h` | each machine's states, commands and phases, in a namespace of the kind of node that runs it |
| `services.h` | each service, in the namespace `Service`: a UDP endpoint, or the name of its shared memory |
| `vehicle.json` | each node's devices with their types, where its commands arrive, and each frame's layout, for `tools/command.py` and `tools/listen.py` |
| `report.txt` | what of the model has no equivalent here, such as a block with no header beside its file |

The three headers are short, and every node includes them:

```cpp
// build/falcon/gen/constants.h
namespace Constant
{
	inline constexpr auto TelemetryPeriod = 100'000'000;
	// ...
	inline constexpr auto GimbalKp = 0.7;
}

// build/falcon/gen/services.h
namespace Service
{
	inline constexpr Udp::endpoint_t telem_general = { "239.255.47.2", 27201 };
	// ...
	inline constexpr char s1_fc_to_s1_gnc[] = "falcon.s1_fc_to_s1_gnc";
}

// build/falcon/gen/enums.h
namespace merlin
{
	enum class engine_State : uint32_t
	{
		Off,
		Startup,
		Running,
		Shutdown,
		Fault
	};
}
```

A node's program is one source file, so the build is one compile per node, with the few sources of `src/core`:

```
g++ -std=c++20 -fno-exceptions -fno-rtti -O1 -g -Wall -I. -Isrc -Ibuild/falcon/gen build/falcon/gen/m1.cpp src/core/*.cpp -o build/falcon/exe/m1
```

`./falcon.sh` builds all twenty-two side by side, starts them, starts the pad's countdown and checks the flight from what the nodes print and the sim's telemetry; `./demo.sh` does the same for the rocket's six.
