# Blocks

## Overview

A block is a piece of hand-written C++ with declared inputs, outputs, state and params. Its definition, a YAML file, says what it reads and writes. A node's dispatch makes an instance of it and binds its ports to the node's devices. The generator writes the block's tokens and each instance's bindings; you write one class with two functions, `init` and `dispatch`.

## Details

### The definition

The file is `<Name>_block.yaml`, in `blocks/` when nodes share it or in `nodes/<node>/blocks/` when it is one node's own. It may sit in any subfolder. A block is found by name alone, the node's own first.

| Key | Meaning |
|---|---|
| `name` | the block's name, and its file's |
| `imports` | the constants and types it uses; not consulted here |
| `params` | values fixed where the block is instanced; each may have a `default` |
| `inputs` | what it reads |
| `outputs` | what it writes |
| `state` | what it keeps between cycles |
| `types` | type names, such as `T`, that its ports may use |

A port's type is `bool`, `u8` to `u64`, `i8` to `i64`, `f32`, `f64`, a type of the model, a machine's enum, which is a `u32` here, or an array of one, such as `f32[3]`. An input may also be a list, `bool[]`, which takes however many devices an instance binds.

### An instance

A dispatch entry instances a block.

| Key | Meaning |
|---|---|
| `block` | the definition's name |
| `name` | the instance's name; the definition's when left out |
| `bind` | what each port and param is bound to |
| `types` | a type for each of the definition's type names |

Binding rules:

- **A port left unbound** uses the device with the port's own name. A port named `nav.pitch` reads or writes the node's `nav.pitch`.
- **An output** is bound to a device's name. That puts the device on the node's blackboard.
- **An input** is bound to a device, one value of an array device (`imu.accel[2]`), or a value. A value is a number, `true` or `false`, a constant, or arithmetic on them such as `-GimbalLimit`: whatever is not written as a name. An input bound to a value is no device at all: it reads as that value.
- **A list input** is bound to a list of devices.
- **A param** is bound to a value: a number, a constant, or arithmetic on them. The name `period` is the node's own period. A param with no default must be bound, or the block finds no such param and does not compile.
- **State** is not bound. Each instance gets a device of its own for it, `<instance>.<name>`.

The manifest can change an instance's binds for one physical node, under `overrides:`. An entry there names a block instance of the node itself. One that names no block of the node, or a block of one of its tasks, is refused, as it would change nothing.

### What you write

For each block, a header beside its YAML, `Pid.h` beside `Pid_block.yaml`, with one class template in the namespace `Block`. It takes the blackboard and four structs, its params, inputs, outputs and state, which each instance fills in, and it has two functions:

```cpp
bool init(T_Blackboard& blackboard);
void dispatch(const nano_t time);
```

- The class includes its tokens, `<Name>_tokens.h`, inside itself. That file is written from the block's YAML by `tools/gen/block2h.py`: a named token for each param and port, of the type the YAML gives. The header declares none of them, so the YAML is the one place that says what the block takes.
- A token has its port's name, a dot written as an underscore: `nav_z` for `nav.z`. One that would have the block's own name, which no member of a class may, takes its kind as well: the `Fresh` block's output is `Fresh_output`.
- The blackboard takes a token between brackets and gives the device's value: `b[Setpoint]` reads, `b[Command] = x` writes. An array's token takes an index first, `b[engine_thrust[i]]`.
- An input can be read and not written: its port is to a const value, so writing to one does not compile. Outputs and state can be both.
- A param's token is a constant, so `if constexpr` can drop code an instance does not need.
- All devices start at zero. `init` sets any that should start otherwise, and returns false to stop the node from starting.
- `dispatch` is called once per cycle, with the cycle's time.
- A block with `types` defines each type name before it includes its tokens, from one of its ports.

A block whose file has no header beside it does not run. Its outputs still go on the blackboard, and `report.txt` says so.

### What is checked

The generator refuses an output or a state that another entry of the node already writes, and names both entries. The compiler refuses the rest:

| A mistake | What refuses it |
|---|---|
| the block's code names a token its YAML doesn't list | the compiler: `'Measured' was not declared in this scope` |
| the block's code writes to an input | the compiler: `assignment of read-only location` |
| an entry leaves out a param that has no default | the compiler: `'LandKv' is not a member of 'BoostGuide_params_t'` |
| an input is bound to a device nothing writes | `StaticBlackboard: no key with this name` |
| an input is bound to a device of another type | `StaticBlackboard: a port is bound to a key of another type` |
| an array port is longer than the array it is bound to | `StaticBlackboard: no key with this name`, for the value past the end |

A type is said once, in the block's YAML, and the block's code takes whatever that is: a param changed there from `f32` to `f64` compiles, and the block computes in double.

### What a block gets for free

- On a node that takes commands, each scalar output can be overridden by the operator, see [Commanding](Commanding.md).
- A state machine's phase can switch an instance's `dispatch` on and off, see [State machine](StateMachine.md).

## Implementation

The PID block's definition:

```yaml
# src_falcon/blocks/Pid_block.yaml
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
```

The tokens generated from it, `build/falcon/gen/blocks/Pid_tokens.h`. Each takes the port of its name from one of the four structs and says its type; `static_input` refuses a port the block could write, and `static_output` and `static_state` one it could not:

```cpp
static constexpr auto Kp = static_param<float>(T_Params::Kp);
static constexpr auto Ki = static_param<float>(T_Params::Ki);
static constexpr auto Kd = static_param<float>(T_Params::Kd);
static constexpr auto Limit = static_param<float>(T_Params::Limit);
static constexpr auto Period = static_param<int64_t>(T_Params::Period);
static constexpr auto Active = static_input<bool>(T_Input::Active);
static constexpr auto Setpoint = static_input<float>(T_Input::Setpoint);
static constexpr auto Measurement = static_input<float>(T_Input::Measurement);
static constexpr auto Rate = static_input<float>(T_Input::Rate);
static constexpr auto Command = static_output<float>(T_Output::Command);
static constexpr auto Integral = static_state<float>(T_State::Integral);
```

The hand-written class, with its comments left out:

```cpp
// src_falcon/blocks/Pid.h
namespace Block
{
	template <typename T_Blackboard, typename T_Params, typename T_Input, typename T_Output, typename T_State>
	class Pid
	{
		#include "blocks/Pid_tokens.h"

	public:
		constexpr Pid() :
			blackboard()
		{

		}

		bool init(T_Blackboard& blackboard)
		{
			this->blackboard = &blackboard;
			return true;
		}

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

	private:
		T_Blackboard* blackboard;
	};
}
```

An instance, in stage 1's guidance node:

```yaml
# src_falcon/nodes/boost_gnc/boost_gnc_node.yaml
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
```

Its four structs and its object, in `build/falcon/gen/s1_gnc.cpp`. A param is a constant, written as the model writes it and braced, so a value its type can't hold does not compile. A port is the name of a device, with its type; an input's is to a const value. The state `Integral` got a device of the instance's own, and the output goes to `ctrl.gimbal_ctrl` because an operator may override it:

```cpp
//block: GimbalPid
struct GimbalPid_params_t
{
	static constexpr float Kp = float{Constant::GimbalKp};
	static constexpr float Ki = float{0.0};
	static constexpr float Kd = float{Constant::GimbalKd};
	static constexpr float Limit = float{Constant::GimbalLimit};
	static constexpr int64_t Period = int64_t{period};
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

and in its `main`:

```cpp
ok = ok && block_GimbalPid.init(state);

block_GimbalPid.dispatch(time);
```

A list input is one port that names each device, and the block reads it by index:

```yaml
# src_falcon/nodes/boost_fc/boost_fc_node.yaml
  - block: All
    name: EnginesReady
    bind:
      Flags: [m1.engine.ready, m2.engine.ready, m3.engine.ready, m4.engine.ready, m5.engine.ready, m6.engine.ready, m7.engine.ready, m8.engine.ready, m9.engine.ready]
      Result: health.engines_ready
```

```cpp
// build/falcon/gen/s1_fc.cpp
struct EnginesReady_input_t
{
	static constexpr static_ports_t<const bool, "m1.engine.ready", "m2.engine.ready", "m3.engine.ready", "m4.engine.ready", "m5.engine.ready", "m6.engine.ready", "m7.engine.ready", "m8.engine.ready", "m9.engine.ready"> Flags = {};
};

// src_falcon/blocks/All.h
bool all = true;
for (size_t i = 0; i < Flags.count; i++)
	all = all && b[Flags[i]];
b[Result] = all;
```

An array port is the same kind of port. When its devices are the values of one array on the blackboard, each the next, the index is the array's own, and `b[engine_thrust[i]]` is one indexed load.

A block with `types` is instanced with a type for each. Every engine uses `Pick` to copy the run command the manifest gave it into a device its machine reads:

```yaml
# src_falcon/blocks/Pick_block.yaml
name: Pick
types:
  - T
inputs:
  - { name: In, type: T }
outputs:
  - { name: Out, type: T }
```

```yaml
# src_falcon/nodes/merlin/merlin_node.yaml
  - block: Pick
    name: RunCommand
    types:
      T: bool
    bind:
      In: s1_fc.flight.engines.outer
      Out: cmd.run
```

Its tokens are written in terms of `T`, so its header says what `T` is before it includes them:

```cpp
// src_falcon/blocks/Pick.h
using T = port_type_t<T_Output::Out>;

#include "blocks/Pick_tokens.h"
```
