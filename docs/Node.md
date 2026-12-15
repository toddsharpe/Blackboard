# Node

## Overview

A node is one program with one cycle. Its file lists, in order, the entries it runs every cycle. From that list `tools/gen/node2cpp.py` writes one source file: a static blackboard that holds the node's devices, an object for each entry, bound to those devices by name, and a `main` that readies each object and then dispatches them in order, forever. A node may also own tasks, which are extra dispatches that run beside it.

## Details

### The node file

| Key | Meaning |
|---|---|
| `name` | the node's kind, which is also its file's name |
| `imports` | the constants and types it uses; not consulted here, see [Vehicle](Vehicle.md) |
| `period` | the cycle's length, in nanoseconds |
| `tasks` | the tasks it owns |
| `dispatch` | its entries, in the order they run |

### The dispatch

Each entry is one object of the node's program, and each runs where it stands.

| Entry | What runs |
|---|---|
| `block: <Name>` | a hand-written block, see [Blocks](Blocks.md) |
| `commands: <name>` | takes the operator's commands, see [Commanding](Commanding.md) |
| `share_rx:`, `share_tx:` | takes or sends a share, see [Share](Share.md) |
| `alarms: <name>` | evaluates the node's alarms, see [Alarms](Alarms.md) |
| `machine: <name>` | runs a state machine, see [State machine](StateMachine.md) |
| `telemetry: <name>` | sends a telemetry frame, see [Telemetry](Telemetry.md) |

Both vehicles keep one order in every node: `Cycle`, commands, the shares it takes, alarms, the machine, its other blocks, the shares it sends, telemetry. The generator does not enforce it.

### The blackboard

A node's state is one blackboard: a `StaticBlackboard` whose keys are the node's devices, each a name and a type. The set is fixed when the node compiles, and the blackboard holds one value for each key and nothing else.

What puts a device there is whatever writes it:

- a block's outputs and its state;
- the commands the node takes;
- the shares it receives, with their receipts;
- its alarms and its machines.

What only reads puts nothing there: a share the node sends, a telemetry, a gate, a block's input. Each must find what it names, as the type it names it, or the node does not compile.

A device is reached by its name, `state.get<"chamber.pressure">()`, which is resolved as the node compiles, or by the hash of its name, the CRC-32, which is how a command finds it as the node runs. A device that is an array is one key, its values side by side, and each value is still a device of its own under the array's name and its index, `fin.position[1]`.

A block reads a device by name, and reads whatever is there: a device written earlier in the dispatch holds this cycle's value, and one written later holds last cycle's. Control makes a block that reads a later device say so with `prev: true`; that is not read here. A device has one writer: the generator refuses a node two of whose entries write the same device, and names both. The one device every receiver of a node writes is `rx.rejected`, its count of frames that weren't what they were taken for.

All devices start at zero, but for a value an alarm compares against, which starts as the model writes it.

### The cycle's time

`Cycle` is an ordinary block, listed first in every node. Its `dispatch` waits for the next period boundary and writes `CycleTime`. The node's `main` reads `CycleTime` once `Cycle` has run and passes it to every other entry's `dispatch`, which is how a share knows when a frame is due and a receipt when one is stale. A node with no `Cycle` has no time to pass and does not compile; the generator never adds `Cycle` itself.

### Init and dispatch

Every entry, generated or hand-written, is an object with the same two functions.

- `init` takes the blackboard, and what else the entry needs: a service, a frame's spec, a machine's tables. `main` calls each in dispatch order and ends the program with status 1 if any returns false.
- `dispatch` takes the cycle's time. `main` calls each in dispatch order. One pass is one cycle.

An entry reaches the blackboard only by the names it was bound to. Those names are template arguments, so a binding is part of the entry's type: it takes no memory, no code runs to make it, and what it names is checked as the node compiles. The blackboard is one static object, `constinit`, so the node allocates nothing.

### Tasks

A task is a second dispatch that belongs to a node, with its own period and its own blackboard.

- It is listed in the node's `tasks:` and its file sits in `nodes/<node>/task/`.
- It exchanges devices with its node only through shares, over shared memory, and the devices keep their names unchanged.
- It has no `Cycle` block, and the generator refuses one. It is written into its node's program, in a namespace of its name, and the node's `main` runs it after each of the node's cycles.
- It runs on its own period, and the node's `main` is all that says when: after each cycle, a loop there makes a pass at each multiple of the task's period that falls in the cycle, with that time. A task faster than its node makes several passes a cycle, and a slower one a pass on the cycles its period falls in. No class dispatches a task.
- The passes of a faster task run back to back, not spread over the cycle: its blocks compute at the task's rate, on what the node sent it that cycle. A cycle the node skips takes its passes with it.
- A machine it runs has enums of the task's own, `fc_ctrl.loop_State`, and the manifest's `overrides:` do not reach its blocks.

The rocket in `src_demo` has one task, `fc_ctrl`, its flight computer's control loop, which runs ten passes of a millisecond after each of the flight computer's ten-millisecond cycles. The Falcon 9 has none: each stage's guidance is a node of its own, a second program on the flight computer.

## Implementation

A Merlin engine controller's node file:

```yaml
# src_falcon/nodes/merlin/merlin_node.yaml
name: merlin
imports:
  - falcon_const
period: 10_000_000
dispatch:
  - block: Cycle
    bind:
      Period: period
  - commands: merlin_commands
  - share_rx: { node: s1_fc, share: boost_to_merlin }
  - machine: engine
  - block: EngineRead
  - block: Pick
    name: RunCommand
    types:
      T: bool
    bind:
      In: s1_fc.flight.engines.outer
      Out: cmd.run
  - block: Above
    name: Lit
    bind:
      Threshold: LitPressure
      Value: chamber.pressure
      Result: chamber.lit
  - block: EngineWrite
    bind:
      Valve: engine.valve
      Igniter: engine.igniter
      Throttle: s1_fc.s1_gnc.guide.throttle
      Gimbal: s1_fc.s1_gnc.ctrl.gimbal
  - share_tx: { node: s1_fc, share: merlin_to_boost }
  - telemetry: merlin_telemetry
```

The program it generates for the centre engine, `build/falcon/gen/m1.cpp`, starts with the node's name, its period and its blackboard, 66 devices. A dotted name is one key, not a nested struct:

```cpp
//m1, a merlin: 66 devices.

extern const char node_name[] = "m1";

static constexpr nano_t period = 10'000'000;

struct State : StaticBlackboard<
	static_key_t<"CycleTime", int64_t>,
	// ...
	static_key_t<"cmd.run", bool>,
	// ...
	static_key_t<"s1_fc.flight.engines.center", bool>,
	// ...
	static_key_t<"engine.current_state", uint32_t>,
	// ...
	static_key_t<"chamber.pressure", float>,
	// ...
{
};

static constinit State state;
```

`State` is a struct of its own so that everything built on the blackboard carries that short name and not the list of keys.

Then each entry, in the order of the dispatch. A block is its four structs, filled in from the entry's binds, and an object of the block's class made of them; `RunCommand` reads the device the manifest gave `m1`:

```cpp
//block: RunCommand
struct RunCommand_params_t
{
};
struct RunCommand_input_t
{
	static constexpr static_port_t<const bool, "s1_fc.flight.engines.center"> In = {};
};
struct RunCommand_output_t
{
	static constexpr static_port_t<bool, "cmd.run_ctrl"> Out = {};
};
struct RunCommand_state_t
{
};
static Block::Pick<State, RunCommand_params_t, RunCommand_input_t, RunCommand_output_t, RunCommand_state_t> block_RunCommand;
```

The other kinds of entry are one object each, of a class of `src/core_s`:

```cpp
//commands: merlin_commands
static StaticCmdReceiver<State, "rx.commands.valid", "rx.commands.invalid", "rx.rejected"> commands;

//share_rx: boost_to_merlin from s1_fc
static StaticShareReceiver<State,
	static_receipt_t<"rx.s1_fc.boost_to_merlin.count", "rx.s1_fc.boost_to_merlin.time", "rx.s1_fc.boost_to_merlin.stamp", "rx.s1_fc.boost_to_merlin.connected", "rx.rejected">,
	static_key_t<"s1_fc.s1_gnc.guide.throttle", float>,
	static_key_t<"s1_fc.s1_gnc.ctrl.gimbal", float>,
	static_key_t<"s1_fc.flight.engines.center", bool>,
	static_key_t<"s1_fc.flight.engines.inner", bool>,
	static_key_t<"s1_fc.flight.engines.outer", bool>> rx_s1_fc_boost_to_merlin;

static StaticStateMachine<State, "engine.current_state", "engine.previous_state", "engine.pending", "engine.tick", "engine.state_entry_time"> machine_engine;
```

`main` follows the dispatch list twice, once to ready each object and then to run them. A `Mux` follows each entry whose values an operator may override, described in [Commanding](Commanding.md); most are left out here:

```cpp
int main()
{
	setvbuf(stdout, nullptr, _IOLBF, 0);

	bool ok = true;
	ok = ok && block_Cycle.init(state);
	// ...
	ok = ok && commands.init(state, Service::cmd_merlin, "m1", command_limits, std::size(command_limits));
	ok = ok && rx_s1_fc_boost_to_merlin.init(state, Service::s1_fc_to_m1, spec_s1_fc_boost_to_merlin, 10'000'000);
	// ...
	if (!ok)
	{
		printf("m1: init failed\n");
		return 1;
	}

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
		// ...
		block_RunCommand.dispatch(time);
		mux_cmd_run.dispatch(time);
		block_Lit.dispatch(time);
		mux_chamber_lit.dispatch(time);
		// ...
		block_EngineWrite.dispatch(time);
		if (static_schedule_t<period, 10'000'000, 0>::due(time))
			tx_s1_fc_merlin_to_boost.dispatch(time);
		if (static_schedule_t<period, TelemetryPeriod, 0>::due(time))
			telem_merlin_telemetry.dispatch(time);
	}
}
```

`watch_engine` prints the machine's state when it changes, `m1 T+  6.11 engine: Startup`, which is what `./falcon.sh` reads the flight from.

A share and a telemetry are written out in each node that runs them, with the node's own names: nine Merlins are nine programs, each with its own sender of `merlin_to_boost`. What they share is the class, `StaticShareSender`, and the code that moves a frame, `ShareLink`, which is in a program once. See [Share](Share.md) and [Telemetry](Telemetry.md).

The generator also writes what the vehicle is made of, for the tools: `build/falcon/gen/vehicle.json` lists every node's devices with their types and every frame's layout.
