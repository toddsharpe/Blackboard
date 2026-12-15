# Share

## Overview

A share carries a set of devices from one node to another, every period. The sender lists a `share_tx` entry and the receiver a `share_rx` entry. Both ends are written from the share's one file, so they pack and unpack the same frame, and the frame is Control's: a node built here and a node built by Control share with each other.

## Details

### The share file

The file is `<name>_share.yaml`, in `share/` when it crosses nodes or in `nodes/<node>/share/` for a node and its task.

| Key | Meaning |
|---|---|
| `name` | the share's name |
| `imports` | the types and enums its devices use; not consulted here |
| `period` | how often it goes and is taken, in nanoseconds |
| `phase` | the offset within the period at which it goes; zero when left out |
| `link` | a second route between the same two nodes, such as a radio |
| `gates` | bool devices of the sender; the share goes only while all are true |
| `pack_bools` | `true` packs its bools eight to a byte in Control; not written here, and the generator stops at one |
| `devices` | the sender's devices it carries, each by name and type |

### The two ends

```yaml
- share_tx: { node: s1_fc, share: merlin_to_boost }   # in the sender's dispatch
- share_rx: { node: m1, share: merlin_to_boost }      # in the receiver's dispatch
```

`node` is the physical node at the other end. Nothing here checks that both ends list the share: a share only one end lists compiles, and its receiver never connects. A share to two nodes is two `share_tx` entries.

### The service

A share goes on the service named for its two ends: `<sender>_to_<receiver>`, with `_<link>` added when the share names one. That service must be declared, or the node names a service that is not there and does not compile. Between a node and its task it is `shared: true`; between two nodes on one computer it may be.

A service carries one share. Its receiver reads two frames a period, and another share's would be among them, so the generator refuses a node that sends or receives two shares through one service. A second share between the same two nodes names a `link`.

### What the receiver gets

- **The devices**, named with the sender in front: s1_fc reads m1's `engine.current_state` as `m1.engine.current_state`. Between a node and its task the names are unchanged. A node can pass a device on: s1_fc sends `s1_gnc.guide.throttle` to each engine, which reads it as `s1_fc.s1_gnc.guide.throttle`. What a node receives is its to write, so each goes on its blackboard.
- **A receipt**, four devices under `rx.<sender>.<share>`:

| Device | Meaning |
|---|---|
| `count` | how many cycles a frame was taken in |
| `time` | the receiver's cycle time when it last took one |
| `stamp` | the sender's cycle time in that frame |
| `connected` | true from taking a frame until a period passes with none |

- **`rx.rejected`**, which counts frames that arrived on the service but were not this share. On a socket that is any other datagram; in shared memory it is a frame another build of the sender wrote, whose schema is not this one.

The two ends run on their own clocks, so a receiver sometimes runs twice between two frames and `connected` drops for a period. Both vehicles judge a link with the `Fresh` block, which asks for a frame within a set time.

### What each end does each cycle

Both ends run once in the share's period, whatever the periods of their nodes: the sender at the share's phase, the receiver at the period's start.

The sender:

1. Returns unless the frame is due: `time % period == phase`.
2. Returns unless every gate is true.
3. Writes the 52-byte header, then each device in the order the file lists them, end to end: little-endian, no padding, a bool a byte, an enum a `u32`.
4. Sends the frame.

The receiver:

1. Returns unless a period has begun: `time % period == 0`.
2. Reads up to two frames.
3. Rejects a frame whose length, sender or schema hash is not this share's.
4. Copies each device of the newest frame that is the share's into its own, and notes the sender's timestamp.
5. Updates the receipt.

A period must be a whole number of each node's cycles, and a phase of the sender's, or the node does not compile: a share cannot go more often than either of its nodes runs. A frame due on a cycle the node skips is not sent, and a receiver that skips the cycle it was due on takes the frame a period later. Control puts a frame's bools after its other devices, and its files list them last, so the order here is the same. A `share_tx` should stand after the blocks that write its devices; placed before one it sends last cycle's value, and nothing here says so. A frame that goes through a socket must fit one datagram, 65,507 bytes, or its node does not compile; the largest of the two vehicles is 334 bytes.

### Shared memory

A share's file does not name its service, so it does not say which kind it rides. The service does: an endpoint or the name of shared memory, and a share's sender and receiver take either at `init`.

On a `shared: true` service there is no socket. Each end opens a triple buffer by the service's name. On Linux that maps a named shared memory object, so the two ends may be two programs. The sender packs the same frame into the buffer's back slot and publishes it; the receiver takes the newest slot and unpacks it when its header is the share's. A receiver's `init` also takes once, to drop a frame left from an earlier run.

## Implementation

The share from each Merlin to stage 1's flight computer:

```yaml
# src_falcon/share/merlin_to_boost_share.yaml
name: merlin_to_boost
imports:
  - merlin_node
period: 10_000_000
devices:
  - { name: engine.current_state, type: merlin.engine_State }
  - { name: chamber.pressure, type: f32 }
  - { name: engine.ready, type: bool }
  - { name: chamber.ok, type: bool }
```

Each node that sends or receives it has the frame's spec, what marks a frame as this share's: the sender's name, the MD5 of the schema text, and that text compressed, which goes out a 16-byte fragment at a time. `tools/gen/share2cpp.py` works them out; the comment above them says the frame's size and its schema:

```cpp
// build/falcon/gen/m1.cpp
//merlin_to_boost from m1: 62 bytes, e:[Off|Startup|Running|Shutdown|Fault]:merlin.engine_State;merlin.engine_State:engine.current_state;f32:chamber.pressure;bool:engine.ready;bool:chamber.ok
static constexpr uint8_t schema_m1_merlin_to_boost[] =
{
	0x6d, 0xca, 0xb1, 0x0a, 0x83, 0x30, 0x14, 0x46, 0xe1, 0x37, 0xca, 0x60, 0xb7, 0xb8, 0xbb, 0x16,
	// ...
};
static constexpr share_spec_t spec_m1_merlin_to_boost = { "m1", { 0x6c, 0xc6, 0xcd, 0x4e, /* ... */ }, schema_m1_merlin_to_boost, 7 };
```

The sender is an object of `StaticShareSender`, with the devices it carries as its template arguments, in the file's order. Each must be on the blackboard as that type, or the class refuses it. It is given the service, which is named for the two physical nodes, the spec and the period, and it runs on the cycles the share is due:

```cpp
// build/falcon/gen/m1.cpp
//share_tx: merlin_to_boost to s1_fc
static StaticShareSender<State,
	static_key_t<"engine.current_state", uint32_t>,
	static_key_t<"chamber.pressure", float>,
	static_key_t<"engine.ready", bool>,
	static_key_t<"chamber.ok", bool>> tx_s1_fc_merlin_to_boost;

ok = ok && tx_s1_fc_merlin_to_boost.init(state, Service::m1_to_s1_fc, spec_m1_merlin_to_boost, 10'000'000);

if (static_schedule_t<period, 10'000'000, 0>::due(time))
	tx_s1_fc_merlin_to_boost.dispatch(time);
```

Its `dispatch` is the packing alone. The header and the sending are a `ShareLink::Sender`'s, the same code for every share of the node:

```cpp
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

template <typename Device>
size_t pack(uint8_t* const buffer) const
{
	const typename Device::T_Value value = static_cast<typename Device::T_Value>(blackboard->template get<Device::name>());
	return pack_le(buffer, value);
}
```

The receiver is an object of `StaticShareReceiver`: the receipt's devices, then the share's, each under the sender's name. It runs on the cycles a period of the share's begins. `s1_fc` has nine, one for each Merlin:

```cpp
// build/falcon/gen/s1_fc.cpp
//share_rx: merlin_to_boost from m1
static StaticShareReceiver<State,
	static_receipt_t<"rx.m1.merlin_to_boost.count", "rx.m1.merlin_to_boost.time", "rx.m1.merlin_to_boost.stamp", "rx.m1.merlin_to_boost.connected", "rx.rejected">,
	static_key_t<"m1.engine.current_state", uint32_t>,
	static_key_t<"m1.chamber.pressure", float>,
	static_key_t<"m1.engine.ready", bool>,
	static_key_t<"m1.chamber.ok", bool>> rx_m1_merlin_to_boost;

ok = ok && rx_m1_merlin_to_boost.init(state, Service::m1_to_s1_fc, spec_m1_merlin_to_boost, 10'000'000);
ok = ok && rx_m2_merlin_to_boost.init(state, Service::m2_to_s1_fc, spec_m2_merlin_to_boost, 10'000'000);
// ...

if (static_schedule_t<period, 10'000'000, 0>::due(time))
	rx_m1_merlin_to_boost.dispatch(time);
if (static_schedule_t<period, 10'000'000, 0>::due(time))
	rx_m2_merlin_to_boost.dispatch(time);
// ...
```

Its `dispatch` unpacks the frame its link took and keeps the receipt:

```cpp
// src/core_s/StaticShareReceiver.h
void dispatch(const nano_t time)
{
	// ...
	uint8_t buffer[ShareLink::Receiver::room(frame_size)];
	const ShareLink::taken_t taken = link.take(buffer);
	if (taken.frame != nullptr)
	{
		size_t offset = share_header_t::size;
		((offset += unpack<Devices>(taken.frame + offset)), ...);
	}

	T_Receipt::update(*blackboard, time, period, taken.frame != nullptr, taken.stamp, taken.rejected);
}

// static_receipt_t
if (taken)
{
	blackboard.template set<Count>(blackboard.template get<Count>() + 1);
	blackboard.template set<Time>(time);
	blackboard.template set<Stamp>(stamp);
	blackboard.template set<Connected>(true);
}

if (time - blackboard.template get<Time>() >= period)
	blackboard.template set<Connected>(false);
```

Taking the frames is the link's, in `src/core/ShareLink.cpp`, and it is in a program once however many shares the node has:

```cpp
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

	//Each frame is read where the last good one isn't, so the newest good one is kept.
	taken_t taken = { nullptr, 0, 0 };
	uint8_t* target = buffer;
	for (size_t i = 0; i < max_frames; i++)
	{
		const size_t length = receiver.read(target, size + 1);
		if (length == 0)
			break;

		if (length != size || !share_header_t::matches(target, spec))
		{
			taken.rejected++;
			continue;
		}

		taken.frame = target;
		taken.stamp = share_header_t::stamp(target);
		target = target == buffer ? buffer + size + 1 : buffer;
	}

	return taken;
}
```

A share that rides a shared-memory service is the same two classes, given the name of the memory where another share is given an endpoint. Between stage 1's flight computer and its guidance, which are two programs on one computer:

```cpp
// build/falcon/gen/services.h
inline constexpr char s1_fc_to_s1_gnc[] = "falcon.s1_fc_to_s1_gnc";

// build/falcon/gen/s1_gnc.cpp
//share_rx: boost_fc_to_gnc from s1_fc
static StaticShareReceiver<State,
	static_receipt_t<"rx.s1_fc.boost_fc_to_gnc.count", "rx.s1_fc.boost_fc_to_gnc.time", "rx.s1_fc.boost_fc_to_gnc.stamp", "rx.s1_fc.boost_fc_to_gnc.connected", "rx.rejected">,
	static_key_t<"s1_fc.flight.enabled.ascent", bool>,
	// ...
	static_key_t<"s1_fc.flight.enabled.landing", bool>> rx_s1_fc_boost_fc_to_gnc;

ok = ok && rx_s1_fc_boost_fc_to_gnc.init(state, Service::s1_fc_to_s1_gnc, spec_s1_fc_boost_fc_to_gnc, 10'000'000);
```

The sender's link builds the frame in the buffer's back slot, where the receiver will read it, and publishes it:

```cpp
// src/core/ShareLink.cpp
uint8_t* ShareLink::Sender::begin(uint8_t* const buffer, const nano_t time)
{
	uint8_t* const frame = shared.is_open() ? shared.back() : buffer;
	share_header_t::pack(frame, spec, time, static_cast<uint64_t>(time / period));
	return frame;
}

void ShareLink::Sender::send(const uint8_t* const frame, const size_t length)
{
	if (shared.is_open())
		shared.publish();
	else if (sender.is_open())
		sender.write(frame, length);
}
```

The memory is `/dev/shm/control.falcon.s1_fc_to_s1_gnc`, laid out as Control lays its own out, so either end can be a node of Control's.
