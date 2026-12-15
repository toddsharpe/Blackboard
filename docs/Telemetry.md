# Telemetry

## Overview

Telemetry is a frame a node sends on a period for whoever is listening: a ground station, a logger. Unlike a share, it has no receiver in the model. Every frame carries a piece of its own schema, as Control's do, so a listener that catches enough of them can name and type every byte knowing only the port.

## Details

### The telemetry file

The file is `<name>_telem.yaml`, in `nodes/<node>/telem/`, or in `telem/` when several nodes send it.

| Key | Meaning |
|---|---|
| `name` | the telemetry's name |
| `imports` | the types and enums its devices use, and the services file; not consulted here |
| `period` | how often it goes, in nanoseconds |
| `phase` | the offset within the period at which it goes; zero when left out |
| `service` | the service it goes on |
| `gates` | bool devices of the node; it goes only while all are true |
| `pack_bools` | `true` packs its bools eight to a byte in Control; not written here, and the generator stops at one |
| `devices` | the node's devices it carries, each by name and type |

A device's type must be the device's on the blackboard, or the node does not compile. Control's device lists, `- include: <name>`, are not read here.

A node sends it by listing `- telemetry: <name>` in its dispatch, after the blocks that write its devices.

### The frame

All integers are little-endian.

| Offset | Bytes | Content |
|---|---|---|
| 0 | 1 | the frame's type |
| 1 | 7 | the sending node's name |
| 8 | 8 | the sender's cycle time |
| 16 | 2 | which fragment of the schema this frame carries |
| 18 | 2 | how many fragments the schema has |
| 20 | 16 | the MD5 of the schema text |
| 36 | 16 | one fragment of the compressed schema |
| 52 | | the payload: every device in the file's order, a bool a byte |

The schema text lists the enums and types the devices use, then each device as `type:name`. It is compressed and cut into 16-byte fragments, and each frame carries the next one. After as many frames as there are fragments, a listener has the whole schema and can check it against the MD5.

A share's frame is the same; only a command's differs.

### Bools

Control carries a frame's bools after every other device, so its files list them last, and the files here are Control's. The payload here is simply in the file's order, each bool a byte, which the schema names `bool:name`. A file that sets `pack_bools: true` cannot be written here.

### Each cycle

The sender does three things:

1. Returns unless the frame is due: `time % period == phase`.
2. Returns unless every gate is true.
3. Writes the header and each device after it, and sends the frame.

### Splitting

Control splits a telemetry too big for one frame into sections. Nothing is split here: a telemetry is one frame, one datagram, and a node whose frame is more than a datagram carries, 65,507 bytes, does not compile. The largest of the two vehicles is the sim's, 334 bytes.

### Overridden devices

Control makes a telemetry that carries an overridable device `X` also carry `X_ctrl`, `X_operator` and `X_override`. The files here do, being Control's, but nothing here asks it. See [Commanding](Commanding.md).

### Link budget

Control adds up each service's frames against its `limit:`. That is not done here, and `limit:` is not read.

## Implementation

Part of a Merlin's telemetry:

```yaml
# src_falcon/nodes/merlin/telem/merlin_telemetry_telem.yaml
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
  - { name: chamber.pressure_ctrl, type: f32 }
  - { name: chamber.pressure_operator, type: f32 }
  # ...
```

Each Merlin's program has the frame's spec, under the node's own name. The comment says its size and its schema, which are Control's for the same file, byte for byte:

```cpp
// build/falcon/gen/m1.cpp
//merlin_telemetry from m1: 165 bytes, e:[Off|Startup|Running|Shutdown|Fault]:merlin.engine_State;merlin.engine_State:engine.current_state;f32:chamber.pressure;...
static constexpr uint8_t schema_m1_merlin_telemetry[] =
{
	// the schema text, compressed
};
static constexpr share_spec_t spec_m1_merlin_telemetry = { "m1", { 0xe3, 0x13, 0xb1, 0xd7, /* ... */ }, schema_m1_merlin_telemetry, 18 };
```

And it has the sender, the same class a share's is, `StaticShareSender`, with the 41 devices the file lists. The service is the one the file names:

```cpp
//telemetry: merlin_telemetry
static StaticShareSender<State,
	static_key_t<"engine.current_state", uint32_t>,
	static_key_t<"chamber.pressure", float>,
	static_key_t<"chamber.pressure_ctrl", float>,
	static_key_t<"chamber.pressure_operator", float>,
	// ...
	static_key_t<"Latency_override", bool>> telem_merlin_telemetry;

ok = ok && telem_merlin_telemetry.init(state, Service::telem_general, spec_m1_merlin_telemetry, TelemetryPeriod);

if (static_schedule_t<period, TelemetryPeriod, 0>::due(time))
	telem_merlin_telemetry.dispatch(time);
```

`TelemetryPeriod` is the model's constant, written into the program by name. The header of each frame is packed by one function, for every share and telemetry:

```cpp
// src/core/share_header.h
static size_t pack(uint8_t* const buffer, const share_spec_t& spec, const nano_t time, const uint64_t sequence)
{
	const uint16_t index = spec.fragments != 0 ? static_cast<uint16_t>(sequence % spec.fragments) : 0;
	memset(buffer, 0, size);
	buffer[0] = type;
	memcpy(buffer + 1, spec.node, share_spec_t::node_size);
	pack_le(buffer + 8, time);
	pack_le(buffer + 16, index);
	pack_le(buffer + 18, spec.fragments);
	memcpy(buffer + 20, spec.hash, share_spec_t::hash_size);
	if (spec.schema != nullptr)
		memcpy(buffer + 36, spec.schema + index * share_spec_t::fragment_size, share_spec_t::fragment_size);

	return size;
}
```

The generator writes each frame's layout into `vehicle.json`, and `tools/listen.py` reads one frame back with it. Every Merlin sends the same telemetry on one service, so the listener names the node, and takes only frames of that node, that size and that schema's hash:

```
$ build/falcon/exe/m1 &
$ python3 tools/listen.py build/falcon/gen/vehicle.json m1 merlin_telemetry --frames 2 --devices engine.current_state,chamber.pressure,chamber.pressure_ctrl,engine.valve,CycleTime
m1 T+  0.00 engine.current_state=0 chamber.pressure=0.00 chamber.pressure_ctrl=0.00 engine.valve=False CycleTime=3706276200000000
m1 T+  0.10 engine.current_state=0 chamber.pressure=0.00 chamber.pressure_ctrl=0.00 engine.valve=False CycleTime=3706276300000000
```

```json
{
	"sender": "m1",
	"name": "merlin_telemetry",
	"kind": "telemetry",
	"service": "telem_general",
	"address": "239.255.47.2",
	"port": 27201,
	"schema": "e:[Off|Startup|Running|Shutdown|Fault]:merlin.engine_State;merlin.engine_State:engine.current_state;...",
	"hash": "e313b1d762d538fd2babca8450a05b28",
	"size": 165,
	"fragments": 18,
```

The frame carries its schema all the same, so a listener that knows nothing of the vehicle reads it too: Control's `tools/decode.py` decodes these frames from the frames alone.

`./falcon.sh` listens to the sim's telemetry this way, and judges the flight from the last frame: the booster landed, the upper stage in orbit.
