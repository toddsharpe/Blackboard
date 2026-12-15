# State machine

## Overview

A state machine sequences a node. It holds one current state, moves between states on commands, and in each state sets outputs on a timeline. Commands come from triggers, which watch the node's devices, and from timeouts, which a state raises after a set time. A machine can also name phases, which switch other blocks on and off.

## Details

### The machine file

The file is `nodes/<node>/sm/<name>_sm.yaml`, or `sm/<name>_sm.yaml` when several kinds of node run it, and the node lists `- machine: <name>` in its dispatch.

| Key | Meaning |
|---|---|
| `name` | the machine's name |
| `outputs` | the devices it sets, each a name and type |
| `triggers` | what raises a command from the node's devices |
| `states` | its states; the first is where it starts |
| `phases` | names switched on in each phase |

A trigger has a `name`, the `command` it raises, and conditions such as `cmd.run == true`:

- `when_all` holds when every condition is true;
- `when_1` holds when any one is.

A state has a `name`, an optional `phase`, `transitions` that map a command to the next state, and a `sequence`. Each sequence entry has a `time` and does one or both of:

- `set`: give outputs values;
- `timeout`: raise a command.

`time` is nanoseconds since the state was entered, a whole number of the node's cycles. `time: "*"` means every cycle in the state; the star must be quoted.

### Its devices

All sit under the machine's name, as `engine.current_state`.

| Device | Meaning |
|---|---|
| `current_state`, `previous_state` | where it is and where it was |
| `pending` | the command buffer; `NoCmd` when empty |
| `tick` | cycles since the state was entered |
| `state_entry_time` | the cycle time it was entered at |
| each output | as declared |
| `current_phase`, `enabled.<Name>` | only when the machine has phases |

A state, a command and a phase are each a `u32` on the blackboard, numbered as Control numbers them, and the machine's enums name the numbers. States are numbered as listed. Commands are `NoCmd`, then each trigger's, then each timeout's, in the order the states' transitions first name them. Phases are `None`, then each in the order the states are first in them.

### Each cycle

1. **Triggers.** If the command buffer is empty, try the triggers in the order listed. The first one that holds puts its command in the buffer. Only triggers whose command the current state has a transition for are tried.
2. **Transition.** If the current state has a transition for the buffered command, move to the next state, set `tick` to zero and note the entry time. Then empty the buffer.
3. **Phases.** Set `current_phase` and every `enabled` flag from the current state's phase.
4. **Sequence.** Run the current state's entries for this tick. After a transition that is the `time: 0` entries; otherwise it is whichever entries fall on this tick. A timeout puts its command in the buffer, where it waits for the next cycle.
5. **Tick.** Add one to `tick`.

Two consequences:

- A timeout's command is acted on one cycle after it is raised, and while it waits the triggers are not tried.
- A machine leaves its first state the same way as any other. A state nothing waits in raises its own command at time zero: `- { time: 0, timeout: GO }`.

### Phases

`phases:` maps each phase to a list of names. For each name the machine has a bool device, `<machine>.enabled.<Name>`, true while the current state's phase lists that name.

- A name that is a hand-written block of the same node is gated: the node runs it only while its flag is true.
- Any other name is just a flag for something to read.

### Checks

The compiler refuses a transition to a state the machine doesn't have, a set of an output it doesn't declare, a trigger on a device that isn't there, and a step whose time is not a whole number of the node's cycles. A transition on a command that no trigger and no timeout raises does not compile either: the command is no member of the machine's enum. Control also fails a build when a timeout raises a command its state has no transition for; that is not checked here.

## Implementation

An engine controller's machine, which both kinds of engine run:

```yaml
# src_falcon/sm/engine_sm.yaml
name: engine
outputs:
  - { name: ready, type: bool }
  - { name: valve, type: bool }
  - { name: igniter, type: bool }
triggers:
  - name: start
    command: START
    when_all:
      - cmd.run == true
  - name: lit
    command: LIT
    when_all:
      - chamber.lit == true
  - name: stop
    command: STOP
    when_all:
      - cmd.run == false
  - name: flameout
    command: FLAMEOUT
    when_all:
      - chamber.lit == false
states:
  - name: Off
    transitions: { START: Startup }
    sequence:
      - { time: 0, set: { ready: true, valve: false, igniter: false } }
  - name: Startup
    transitions: { LIT: Running, STOP: Shutdown, NOLIGHT: Fault }
    sequence:
      - { time: 0, set: { ready: false, valve: true, igniter: true } }
      - { time: 1_500_000_000, timeout: NOLIGHT }
  - name: Running
    transitions: { STOP: Shutdown, FLAMEOUT: Fault }
    sequence:
      - { time: 0, set: { igniter: false } }
  - name: Shutdown
    transitions: { DONE: Off }
    sequence:
      - { time: 0, set: { valve: false, igniter: false } }
      - { time: 500_000_000, timeout: DONE }
  - name: Fault
    sequence:
      - { time: 0, set: { ready: false, valve: false, igniter: false } }
```

Its enums for a Merlin, in `build/falcon/gen/enums.h`, in a namespace of the kind of node:

```cpp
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
namespace merlin
{
	enum class engine_Command : uint32_t
	{
		NoCmd,
		START,
		LIT,
		STOP,
		FLAMEOUT,
		NOLIGHT,
		DONE
	};
}
```

The machine is not code of its own. It is three tables in the node's program, `build/falcon/gen/m1.cpp`, which one class runs. A trigger is its command and a test of the blackboard. A step is its state, its tick, what it sets and the command it raises; `static_ticks_t` turns a time into ticks and refuses one that is not a whole number of cycles, so at a 10 ms period `time: 1_500_000_000` is tick 150:

```cpp
static constexpr static_trigger_t<State> engine_triggers[] =
{
	{ uint32_t(merlin::engine_Command::START), [](const State& b) { return alarm_compare(AlarmOp::eq, b.get<"cmd.run">(), true); } },  //start
	{ uint32_t(merlin::engine_Command::LIT), [](const State& b) { return alarm_compare(AlarmOp::eq, b.get<"chamber.lit">(), true); } },  //lit
	// ...
};
static constexpr static_transition_t engine_transitions[] =
{
	{ uint32_t(merlin::engine_State::Off), uint32_t(merlin::engine_Command::START), uint32_t(merlin::engine_State::Startup) },
	{ uint32_t(merlin::engine_State::Startup), uint32_t(merlin::engine_Command::LIT), uint32_t(merlin::engine_State::Running) },
	// ...
};
static constexpr static_step_t<State> engine_steps[] =
{
	// ...
	{ uint32_t(merlin::engine_State::Startup), static_ticks_t<0, period>::value, [](State& b) { b.set<"engine.ready_ctrl">(false); b.set<"engine.valve_ctrl">(true); b.set<"engine.igniter_ctrl">(true); }, 0 },
	{ uint32_t(merlin::engine_State::Startup), static_ticks_t<1'500'000'000, period>::value, nullptr, uint32_t(merlin::engine_Command::NOLIGHT) },
	// ...
};
static constexpr static_machine_t<State> engine_machine =
{
	engine_triggers, std::size(engine_triggers),
	engine_transitions, std::size(engine_transitions),
	engine_steps, std::size(engine_steps),
	nullptr
};
static StaticStateMachine<State, "engine.current_state", "engine.previous_state", "engine.pending", "engine.tick", "engine.state_entry_time"> machine_engine;
static StaticStateWatch<State, "engine.current_state"> watch_engine;
```

The outputs are set as `engine.valve_ctrl` because an operator may override them, see [Commanding](Commanding.md). The class that runs the tables, `src/core_s/StaticStateMachine.h`, is the five steps above, with its reads and writes of the machine's devices left out:

```cpp
void dispatch(const nano_t time)
{
	// ...
	//Triggers
	for (size_t i = 0; i < machine->trigger_count; i++)
	{
		const static_trigger_t<T_Blackboard>& trigger = machine->triggers[i];
		if (pending == no_command && find(current, trigger.command) != nullptr && trigger.holds(b))
			pending = trigger.command;
	}

	//Transition
	const static_transition_t* const transition = pending != no_command ? find(current, pending) : nullptr;
	if (transition != nullptr)
	{
		b.template set<Previous>(static_cast<decltype(b.template get<Previous>())>(current));
		current = transition->next;
		tick = 0;
		b.template set<EntryTime>(time);
	}
	pending = no_command;
	// ...

	//Phases
	if (machine->phase != nullptr)
		machine->phase(b, current);

	//Sequence
	for (size_t i = 0; i < machine->step_count; i++)
	{
		const static_step_t<T_Blackboard>& step = machine->steps[i];
		if (step.state != current || (step.tick != static_step_t<T_Blackboard>::every_tick && step.tick != tick))
			continue;

		if (step.set != nullptr)
			step.set(b);
		if (step.timeout != no_command)
			pending = step.timeout;
	}

	//Tick
	// ...
	b.template set<Tick>(tick + 1);
}
```

`watch_engine` prints the state when it changes, by its name:

```
m1 T+  0.00 engine: Off
m1 T+  6.11 engine: Startup
m1 T+  6.44 engine: Running
m1 T+ 30.06 engine: Shutdown
```

Stage 1's flight machine has phases. Each names a flag, and the flags go to the guidance node in a share, which steers by them:

```yaml
# src_falcon/nodes/boost_fc/sm/flight_sm.yaml
  - name: Ascent
    phase: Ascent
    transitions: { MECO: Meco }
phases:
  Ascent:
    - ascent
```

```cpp
// build/falcon/gen/s1_fc.cpp, the last of flight_machine's fields
[](State& b, const uint32_t state)
{
	const uint32_t phase = state < std::size(flight_phases) ? flight_phases[state] : uint32_t(boost_fc::flight_Phase::None);
	b.set<"flight.current_phase">(phase);
	b.set<"flight.enabled.ascent">(phase == uint32_t(boost_fc::flight_Phase::Ascent));
	b.set<"flight.enabled.flip">(phase == uint32_t(boost_fc::flight_Phase::Flip));
	b.set<"flight.enabled.entry">(phase == uint32_t(boost_fc::flight_Phase::Entry));
	b.set<"flight.enabled.aero">(phase == uint32_t(boost_fc::flight_Phase::Aero));
	b.set<"flight.enabled.landing">(phase == uint32_t(boost_fc::flight_Phase::Landing));
}
```

```yaml
# src_falcon/share/boost_fc_to_gnc_share.yaml
devices:
  - { name: flight.enabled.ascent, type: bool }
```

A phase that names a hand-written block of the same node gates it: the node's `main` runs that block only while its flag is true. The rocket in `src_demo` does this:

```cpp
// build/demo/gen/fc1.cpp
		if (state.get<"flight.enabled.BurnoutDetect">())
			block_BurnoutDetect.dispatch(time);
```
