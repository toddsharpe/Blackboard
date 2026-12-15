# Alarms

## Overview

An alarm is a named bool that is true while a set of conditions holds. A node lists its alarms in one file and one `alarms` entry in its dispatch. Each alarm can be inhibited by the operator, latches a flag when it trips, and lets the operator change the limits it compares against.

## Details

### The alarm file

The file is `nodes/<node>/alarms/<node>_alarms.yaml`. Its name ends in `_alarms` and is the file's name. The node lists `- alarms: <name>` in its dispatch, before its state machine, so the machine can act on an alarm in the same cycle.

Each entry of `alarms:` has a `name` and its conditions:

- `when_all` holds when every condition is active;
- `when_1` holds when any one is.

### A condition

```yaml
- { value1: nav.rate, op: gt, value2: TumbleRate, persistence: 10 }
```

| Key | Meaning |
|---|---|
| `value1`, `value2` | the two things compared |
| `op` | `gt`, `gte`, `lt`, `lte`, `eq` or `ne` |
| `persistence` | how many cycles in a row the comparison must be true before the condition is active; 1 or more |

One of the two values is a channel, a device of the node. The other is a second channel of the same type, or a value: a number, `true` or `false`, a state's name, a constant, or arithmetic on them. A value takes the channel's type. A bool compares only by `eq` or `ne`.

### What each alarm gives the node

For an alarm named `falling`:

| Device | Operator commands it | Meaning |
|---|---|---|
| `alarm.falling` | no | the alarm |
| `alarm.falling_inhibit` | yes | while true, the alarm is held false |
| `alarm.falling_alarmed` | yes | latches true when the alarm is true; commanded false to reset |
| `alarm.falling_<n>_count` | no | condition `n`'s run of true cycles, when its persistence is over 1 |
| `alarm.falling_<n>_value<1 or 2>` | by override | the value condition `n` compares against, when it is not a channel |

Conditions are numbered from 1. A value's device is named for the condition and for the side it was written on, so a constant written as `value2` in the first condition is `alarm.falling_1_value2`.

That device is overridable like any block output, with `alarm.falling_1_value2_override` and `alarm.falling_1_value2_operator`, so the operator can change a limit while the node runs. See [Commanding](Commanding.md).

On a node with no `commands` entry there is no operator: a value is one device that starts as the model writes it and stays so.

### Each cycle

For each alarm, in the order listed:

1. Each condition with a persistence over 1 updates its count: one more while its comparison is true, up to the persistence, and zero as soon as it is false.
2. The alarm is set: not inhibited, and all (or any) of its conditions active. A condition is active when its comparison is true, or when its count has reached its persistence.
3. The latch is set if the alarm is true. Nothing in the alarms clears it.

Three consequences:

- An inhibited alarm does not latch.
- Counts keep running while an alarm is inhibited, so it returns at once when the inhibit is lifted.
- A reset does not hold while the alarm is still true: the latch sets again in the same cycle.

A channel written later in the dispatch is read as last cycle's value. An overridden limit takes effect one cycle after the command arrives.

### Changing a limit per node

In Control the manifest can rebind an alarm's value for one physical node, under the alarm file's name. That is not read here: a manifest's `overrides:` reach only a block's binds. An operator can still change a limit on a running node, by overriding it.

## Implementation

A flight termination system's alarms, the rules a stage must keep while it climbs:

```yaml
# src_falcon/nodes/afts/alarms/afts_alarms.yaml
name: afts_alarms
imports:
  - falcon_const
alarms:
  - name: tumbling
    when_1:
      - { value1: nav.rate, op: gt, value2: TumbleRate, persistence: 10 }
      - { value1: nav.rate, op: lt, value2: -TumbleRate, persistence: 10 }
  - name: off_course
    when_1:
      - { value1: nav.pitch, op: lt, value2: PitchFloor, persistence: 10 }
      - { value1: nav.pitch, op: gt, value2: PitchCeiling, persistence: 10 }
  - name: falling
    when_all:
      - { value1: nav.climb, op: lt, value2: FallRate, persistence: 20 }
```

```yaml
# src_falcon/nodes/afts/afts_node.yaml
dispatch:
  # ...
  - alarms: afts_alarms
  - machine: afts
```

The devices on the node's blackboard, `build/falcon/gen/s1_afts.cpp`. A limit starts as the constant the model names, written as the type of the channel it is compared with:

```cpp
static_key_t<"alarm.tumbling", bool>,
static_key_t<"alarm.tumbling_inhibit", bool>,
static_key_t<"alarm.tumbling_alarmed", bool>,
static_key_t<"alarm.tumbling_1_value2", float>,
static_key_t<"alarm.tumbling_1_value2_ctrl", float, float{TumbleRate}>,
static_key_t<"alarm.tumbling_1_value2_override", bool>,
static_key_t<"alarm.tumbling_1_value2_operator", float>,
static_key_t<"alarm.tumbling_1_count", uint32_t>,
static_key_t<"alarm.tumbling_2_value2", float>,
static_key_t<"alarm.tumbling_2_value2_ctrl", float, float{-TumbleRate}>,
// ...
```

The alarms are not code of their own. They are the template arguments of one object, named for the file, each alarm and each condition by the names of its devices:

```cpp
//alarms: afts_alarms
static StaticAlarms<State,
	static_alarm_t<"alarm.tumbling", "alarm.tumbling_inhibit", "alarm.tumbling_alarmed", AlarmWhen::one,
		static_condition_t<"nav.rate", AlarmOp::gt, "alarm.tumbling_1_value2", 10, "alarm.tumbling_1_count">,
		static_condition_t<"nav.rate", AlarmOp::lt, "alarm.tumbling_2_value2", 10, "alarm.tumbling_2_count">>,
	static_alarm_t<"alarm.off_course", "alarm.off_course_inhibit", "alarm.off_course_alarmed", AlarmWhen::one,
		static_condition_t<"nav.pitch", AlarmOp::lt, "alarm.off_course_1_value2", 10, "alarm.off_course_1_count">,
		static_condition_t<"nav.pitch", AlarmOp::gt, "alarm.off_course_2_value2", 10, "alarm.off_course_2_count">>,
	static_alarm_t<"alarm.falling", "alarm.falling_inhibit", "alarm.falling_alarmed", AlarmWhen::all,
		static_condition_t<"nav.climb", AlarmOp::lt, "alarm.falling_1_value2", 20, "alarm.falling_1_count">>> alarms_afts_alarms;
static StaticWatch<State, "alarm.tumbling", "alarm.off_course", "alarm.falling"> watch_alarms_afts_alarms;
```

The class, `src/core_s/StaticAlarms.h`, is the three steps above. A condition compares two devices, which must hold the same type, and keeps its count:

```cpp
// static_condition_t
const bool test = alarm_compare(Op, blackboard.template get<Value1>(), blackboard.template get<Value2>());
if constexpr (Persistence == 1)
{
	return test;
}
else
{
	const uint32_t run = blackboard.template get<Count>();
	const uint32_t count = !test ? 0 : (run < Persistence ? run + 1 : Persistence);
	blackboard.template set<Count>(count);
	return count >= Persistence;
}

// static_alarm_t
//Every condition updates its count, whatever the others say.
const bool actives[] = { Conditions::update(blackboard)... };
bool held = When == AlarmWhen::all;
for (const bool active : actives)
	held = When == AlarmWhen::all ? (held && active) : (held || active);

const bool value = !blackboard.template get<Inhibit>() && held;
blackboard.template set<Alarm>(value);
blackboard.template set<Alarmed>(blackboard.template get<Alarmed>() || value);
```

A limit's `Mux` runs right after the alarms, so what the alarms compare against next cycle is the operator's value while its override holds:

```cpp
//override: alarm.tumbling_1_value2
struct mux_alarm_tumbling_1_value2_input_t
{
	static constexpr static_port_t<const float, "alarm.tumbling_1_value2_ctrl"> Value1 = {};
	static constexpr static_port_t<const float, "alarm.tumbling_1_value2_operator"> Value2 = {};
	static constexpr static_port_t<const bool, "alarm.tumbling_1_value2_override"> Select = {};
};
struct mux_alarm_tumbling_1_value2_output_t
{
	static constexpr static_port_t<float, "alarm.tumbling_1_value2"> Value = {};
};

alarms_afts_alarms.dispatch(time);
watch_alarms_afts_alarms.dispatch(time);
mux_alarm_tumbling_1_value2.dispatch(time);
```

`watch` prints an alarm when it changes, as it does on stage 1 when the booster flips after its engines cut off:

```
s1_afts T+ 32.46 alarm.tumbling = true
s1_afts T+ 36.08 alarm.tumbling = false
```

The commands an operator sends for these, each a device of the node:

```
$ python3 tools/command.py build/falcon/gen/vehicle.json s1_afts alarm.tumbling_inhibit=true
s1_afts: alarm.tumbling_inhibit = True (bool) -> 239.255.49.7:27407
$ python3 tools/command.py build/falcon/gen/vehicle.json s1_afts alarm.tumbling_1_value2_operator=40 alarm.tumbling_1_value2_override=true
s1_afts: alarm.tumbling_1_value2_operator = 40.0 (f32) -> 239.255.49.7:27407
s1_afts: alarm.tumbling_1_value2_override = True (bool) -> 239.255.49.7:27407
```

Anything else in the node can use an alarm by its device. The system's machine terminates the flight on any of the three, and its telemetry carries each:

```yaml
# src_falcon/nodes/afts/sm/afts_sm.yaml
  - name: violation
    command: TERMINATE
    when_1:
      - alarm.tumbling == true
      - alarm.off_course == true
      - alarm.falling == true
```
