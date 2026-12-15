# Commanding

## Overview

An operator changes a node's devices by sending commands, one device per frame. A node says which devices it takes in a command set and lists one `commands` entry in its dispatch. Listing that entry also turns on operator overrides, with nothing more to write: every value a block, a state machine or an alarm's limit produces on that node can then be replaced by a value the operator sends.

## Details

### The command set

The file is `nodes/<node>/commands/<node>_commands.yaml`. Its name ends in `_commands` and is the file's name.

| Key | Meaning |
|---|---|
| `name` | the set's name |
| `service` | the service its frames arrive on |
| `commands` | the devices a command may set, each a name and one scalar type |

Each command is a device the node takes from outside, so each goes on the node's blackboard. A node lists at most one `commands` entry.

### A command frame

A command is 32 bytes, the frame Control's operators send. All integers are little-endian.

| Offset | Bytes | Content |
|---|---|---|
| 0 | 1 | the frame's type, a command |
| 1 | 7 | the name of the physical node it is for |
| 8 | 8 | the sender's timestamp |
| 16 | 4 | the CRC-32 of the device's name |
| 20 | 1 | the value's type code |
| 24 | 8 | the value |

### What the receiver does each cycle

1. It reads up to sixteen frames from its service.
2. A frame that is not a command adds one to `rx.rejected`.
3. A command for another node is ignored. Nodes of one kind share a service, so each sees the others' commands.
4. A command whose hash is one of the node's devices, and whose type code is that device's, sets the device and adds one to `rx.commands.valid`.
5. Any other command adds one to `rx.commands.invalid`: an unknown hash, another type, a float that is not a number, or a number an enum's device has no member for.

A command sets its device once. The device keeps that value until another command, or the node's own code, changes it.

A command finds its device on the blackboard itself, by the hash of its name, so it can set any device the node has, not only the ones its command set lists. Control takes only the commands a node declares; that is not done here.

A state, a command and a phase are each a `u32` on the blackboard, which would take any number. So the receiver is given each device that holds an enum with how many members the enum has, and refuses a number past them, as Control does: a machine commanded to a state it doesn't have would never leave it.

### Operator overrides

On a node with a `commands` entry, each overridable value `X` becomes four devices and two commands:

| Device | Written by | Meaning |
|---|---|---|
| `X_ctrl` | the block, machine or alarm | what it computed |
| `X_override` | a command | whether the operator's value is used |
| `X_operator` | a command | the operator's value |
| `X` | a `Mux` block | what every reader sees |

A `Mux` block runs right after the writer, every cycle, and sets `X` to `X_operator` while `X_override` is true and to `X_ctrl` otherwise. The writer itself does not change: it writes its output as before, and the generator binds that output to `X_ctrl`.

What is overridable:

- every scalar output of a hand-written block;
- every output a state machine declares;
- every value an alarm compares against, see [Alarms](Alarms.md).

What is not: arrays, a block's state, a machine's own state such as `current_state`, and received devices. An alarm itself is not overridable either; it has an inhibit and a latch the operator commands.

`Mux` is a block of the model, not of the generator: `blocks/Mux_block.yaml` and `blocks/Mux.h`. A node with overridable values and no such block does not compile.

A node with no `commands` entry gets no overrides.

## Implementation

The pad takes one command of its own, which starts the countdown:

```yaml
# src_falcon/nodes/pad/commands/pad_commands.yaml
name: pad_commands
imports:
  - services_svc
service: cmd_pad
commands:
  - { name: cmd.start, type: bool }
```

```yaml
# src_falcon/nodes/pad/pad_node.yaml
dispatch:
  - commands: pad_commands
```

Every node's commands are taken by one class, `StaticCmdReceiver` in `src/core_s/StaticCmdReceiver.h`. What the generator writes for a node is the command's device and the receiver's counts, as keys of the blackboard, and one object, given the node's commands service, its own name and its enum devices:

```cpp
// build/falcon/gen/pad1.cpp
struct State : StaticBlackboard<
	// ...
	static_key_t<"cmd.start", bool>,
	static_key_t<"rx.commands.valid", uint32_t>,
	static_key_t<"rx.commands.invalid", uint32_t>,
	static_key_t<"rx.rejected", uint32_t>,
	// ...

//commands: pad_commands
static StaticCmdReceiver<State, "rx.commands.valid", "rx.commands.invalid", "rx.rejected"> commands;
//Each enum device, with how many values it has.
static constexpr static_limit_t command_limits[] =
{
	{ blackboard_id("s1_fc.flight.current_state"), 12 },
	// ...
	{ blackboard_id("countdown.current_state"), 7 },
	{ blackboard_id("countdown.previous_state"), 7 },
	{ blackboard_id("countdown.pending"), 9 },
};

ok = ok && commands.init(state, Service::cmd_pad, "pad1", command_limits, std::size(command_limits));

commands.dispatch(time);
```

There is no table of commands. The receiver takes each frame apart and asks the blackboard to set the device of that hash as that type, unless `within` finds the device is an enum's and the number past its members:

```cpp
// src/core_s/StaticCmdReceiver.h
void take(const uint8_t* const buffer, const size_t length)
{
	//Not a command.
	if (length != frame_size || buffer[0] != frame_type)
	{
		if constexpr (Rejected.value[0] != '\0')
			blackboard->template set<Rejected>(blackboard->template get<Rejected>() + 1);
		return;
	}

	//Another node's.
	if (memcmp(buffer + 1, node, node_size) != 0)
		return;

	BlackboardID device = 0;
	unpack_le(buffer + 16, device);
	const uint8_t type = buffer[20];
	const TypeCode type_code = static_cast<TypeCode>(type);
	const frame_value_t value = { buffer + 24 };
	count(type <= static_cast<uint8_t>(TypeCode::f64) && value.is_number(type_code) && within(type_code, device, value) && set(type_code, device, value));
}
```

The blackboard knows every key's hash as it compiles, so setting by hash is a comparison against each key of that type, with nothing looked up in memory. A key of another type leaves nothing behind in the code:

```cpp
// src/core_s/StaticBlackboard.h
template <typename T>
bool set(const BlackboardID id, const T value)
{
	return (static_store(static_begin(static_cast<static_value_t<Keys>&>(values).value), Keys::ids.data(), Keys::size, id, value) || ...);
}
```

An engine's machine declares the output `valve`. On the engine node's blackboard it is four devices:

```cpp
// build/falcon/gen/m1.cpp
static_key_t<"engine.valve", bool>,
static_key_t<"engine.valve_ctrl", bool>,
static_key_t<"engine.valve_override", bool>,
static_key_t<"engine.valve_operator", bool>,
```

The machine's steps set `engine.valve_ctrl`, a `Mux` is bound to all four, and the node runs the `Mux` right after the machine:

```cpp
// build/falcon/gen/m1.cpp
{ uint32_t(merlin::engine_State::Startup), static_ticks_t<0, period>::value, [](State& b) { b.set<"engine.ready_ctrl">(false); b.set<"engine.valve_ctrl">(true); b.set<"engine.igniter_ctrl">(true); }, 0 },

//override: engine.valve
struct mux_engine_valve_input_t
{
	static constexpr static_port_t<const bool, "engine.valve_ctrl"> Value1 = {};
	static constexpr static_port_t<const bool, "engine.valve_operator"> Value2 = {};
	static constexpr static_port_t<const bool, "engine.valve_override"> Select = {};
};
struct mux_engine_valve_output_t
{
	static constexpr static_port_t<bool, "engine.valve"> Value = {};
};
static Block::Mux<State, static_none_t, mux_engine_valve_input_t, mux_engine_valve_output_t, static_none_t> mux_engine_valve;

machine_engine.dispatch(time);
// ...
mux_engine_valve.dispatch(time);
```

The `Mux` block itself:

```yaml
# src_falcon/blocks/Mux_block.yaml
name: Mux
types:
  - T
inputs:
  - { name: Value1, type: T }
  - { name: Value2, type: T }
  - { name: Select, type: bool }
outputs:
  - { name: Value, type: T }
```

```cpp
// src_falcon/blocks/Mux.h
void dispatch(const nano_t time)
{
	T_Blackboard& b = *blackboard;
	b[Value] = b[Select] ? b[Value2] : b[Value1];
}
```

The generator lists each node's devices with their types, and where its commands arrive, in `vehicle.json`:

```json
"pad1": {
	"kind": "pad",
	"commands": {
		"address": "239.255.49.1",
		"port": 27401
	},
	"devices": {
		"CycleTime": "i64",
		"CycleTime_ctrl": "i64",
		"CycleTime_override": "bool",
		"CycleTime_operator": "i64",
```

`tools/command.py` sends the frame from a shell. It reads the service and each device's type from that file, and takes a state's name for a device that holds a machine's state:

```
$ python3 tools/command.py build/falcon/gen/vehicle.json pad1 cmd.start=true
pad1: cmd.start = True (bool) -> 239.255.49.1:27401
$ python3 tools/command.py build/falcon/gen/vehicle.json m5 cmd.run_operator=false cmd.run_override=true
m5: cmd.run_operator = False (bool) -> 239.255.49.4:27404
m5: cmd.run_override = True (bool) -> 239.255.49.4:27404
$ python3 tools/command.py build/falcon/gen/vehicle.json m1 engine.current_state=Fault
m1: engine.current_state = 4 (u32) -> 239.255.49.4:27404
```

The second shuts engine 5 down whatever the flight computer asks of it. The third is a command Control would refuse, since a machine's state is no command of the node's: here it puts the engine's machine in `Fault`.

`./demo.sh` overrides a value in its flight, and releases it: the flight computer's barometer pressure reads 5 while the override holds, and what was computed, 101325, once it is released.
