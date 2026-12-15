# Platform and boards

## Overview

The generated code, the blocks and the classes a node is built from are portable C++20. What touches the operating system is a few files of `src/core`: a clock, two socket classes and a shared-memory triple buffer. Both vehicles share them. There is no platform layer above them and no `main` of the platform's: each node's `main` is generated into its own program. A board gives a node's blocks access to its hardware. Linux is what runs today. On it the Falcon 9's boards reach a simulated rocket, the `sim` node; the small rocket in `src_demo` simulates its one board inside the node's own program.

## Details

### What the core provides

| Piece | File | Used by | For |
|---|---|---|---|
| `get_time`, `sleep_until` | `core/clock.h` | the `Cycle` block | the clock, and waiting for the next cycle |
| `Udp::Receiver` | `core/Udp.h` | the command receiver and share receivers | reading frames from a service |
| `Udp::Sender` | `core/Udp.h` | telemetry and share senders | sending frames to a service |
| `Shm::TripleBuffer` | `core/Shm.h`, `core/Shm.cpp` | shares over shared memory | handing the newest frame from one writer to one reader, in one program or two |
| `ShareLink::Sender`, `ShareLink::Receiver` | `core/ShareLink.h`, `core/ShareLink.cpp` | every share and telemetry | a frame's header, and moving it by whichever of the two a service is |
| `main` | generated, in each `<node>.cpp` | | starting the node and running its cycles |

The rest of `src/core` touches nothing: the CRC that hashes a device's name, little-endian packing, the frame header, type codes and the comparisons an alarm makes.

### How a node starts and runs

`tools/gen/node2cpp.py` writes a `main` at the end of every node's program. It is the node's dispatch list, twice.

1. Standard output is set to a line at a time, so what the node prints shows at once in a file or a pipe.
2. The node's blackboard and each entry's object are static. The blackboard starts at zero, but for an alarm's limits.
3. `init` runs on each entry in dispatch order, then on each task. Any failure prints `<node>: init failed` and ends the program with status 1.
4. Then, forever: each entry's `dispatch` in order, then each task's, a pass at each multiple of its period that falls in the cycle.

Nothing asks the loop to stop. A node runs until it is killed.

The node's name is in its program as `node_name`, which is how a Linux board knows whose datagrams to send.

### Who waits

`main` does not pace the loop. The `Cycle` block does: it is the first block of every node, and its `dispatch` waits until the next multiple of the node's period, then writes that time as `CycleTime`. Every node on a host therefore runs on the same grid. Its `Spin` param chooses a busy wait over a sleep, for a node with a core to itself.

`Cycle` also reports `SkippedCycles`, how many periods were missed, `Latency`, how late the node woke, and `CycleDuration`, how long the last cycle's work took.

### Sockets

Each networked object owns one socket and opens it in `init` with the service's address and port.

- **`Udp::Receiver`**: `init(endpoint)` binds to the port and joins the group if the address is multicast, taking only that group's frames. `read` never blocks and returns 0 when nothing waits.
- **`Udp::Sender`**: `init(endpoint)`, then `write(buffer, length)`.

Every socket uses the loopback interface, multicast included. So a whole vehicle runs on one host with no setup, and on one host only: nothing names another interface yet.

### Shared memory

`Shm::TripleBuffer` holds three slots. The writer fills `back()` and calls `publish()`; the reader calls `take()`, which reports whether something new arrived, and reads `front()`. Neither ever waits for the other.

A service marked `shared: true` is one triple buffer, and each end calls its `init` with the service's name and a frame's size. `init` maps a shared memory object of that name, `/dev/shm/control.<namespace>.<service>`, which holds which slot each side has and then the three slots. Two programs that map it share one buffer, so a flight computer and its guidance run as two processes on two cores. The first to map it sets it up, under a file lock. The object outlives the programs; a receiver drops whatever an earlier run left in it.

The object is laid out as Control lays its own out, and named the same, so one end may be a node Control built.

### Boards

Hardware is reached from blocks, not from the core. Each kind of board is a header, and blocks call it:

- `boards/Engine.h` declares what an engine controller's board reads and drives, and `EngineBoard::read` and `write`.
- The engine nodes' `EngineRead` and `EngineWrite` blocks call them. Nothing else in the node knows the board.

Here a board's header also defines it, for Linux, where every board is the same few lines: `write` sends what the node drives to the `sim` node as one datagram, with the node's name in front, and `read` takes the newest datagram the sim sent back. The sim node is an ordinary node of the model whose own board, `boards/Sim.h`, is the other end: it reads what every board drove, its blocks fly both stages one cycle, and it writes every board's sensors. So the simulation is reached only through board reads and writes, and the nodes' models and blocks are the ones that would run on hardware.

What a board sends and takes is laid out as Control's boards are, so Control's sim can fly these nodes, and this sim Control's.

### Porting

Another platform needs its own clock, a receiver and a sender class with the same `init`, `read` and `write`, a triple buffer with an `init` that takes a name and a size, and each board's `read` and `write`.

Three things are not finished:

- Nothing picks a platform. `src/core/clock.h`, `Udp.h` and `Shm.h` are the POSIX ones, and a port replaces them.
- A board's header holds its Linux definition, so a port needs the two apart.
- Nothing runs around a cycle: Control's platform has a hook before and after each, and there is none here.

## Implementation

The clock, `src/core/clock.h`:

```cpp
//The monotonic clock, in nanoseconds.
inline nano_t get_time()
{
	timespec spec = {};
	clock_gettime(CLOCK_MONOTONIC, &spec);
	return static_cast<nano_t>(spec.tv_sec) * 1000000000 + spec.tv_nsec;
}

inline void sleep_until(const nano_t time)
{
	timespec wake = {};
	wake.tv_sec = static_cast<time_t>(time / 1000000000);
	wake.tv_nsec = static_cast<long>(time % 1000000000);
	clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &wake, nullptr);
}
```

A node's `main`, the flight computer of the small rocket, which has a task. Most entries are left out:

```cpp
// build/demo/gen/fc1.cpp
int main()
{
	//A line at a time, so what the node prints shows at once in a file or a pipe.
	setvbuf(stdout, nullptr, _IOLBF, 0);

	bool ok = true;
	ok = ok && block_Cycle.init(state);
	// ...
	ok = ok && fc_ctrl::init();
	if (!ok)
	{
		printf("fc1: init failed\n");
		return 1;
	}

	//One pass is one cycle: each entry of the dispatch in the order the node's file lists them, then its tasks.
	while (true)
	{
		block_Cycle.dispatch(0);
		// ...
		const nano_t time = state.get<"CycleTime">();
		// ...
		//fc_ctrl runs on its own period: a pass at each multiple of it that falls in this cycle, with that time.
		for (nano_t pass = (time + fc_ctrl::period - 1) / fc_ctrl::period * fc_ctrl::period; pass < time + period; pass += fc_ctrl::period)
			fc_ctrl::dispatch(pass);
	}
}
```

The wait, in `src_falcon/blocks/Cycle.h`:

```cpp
void dispatch(const nano_t time)
{
	T_Blackboard& b = *blackboard;
	const nano_t last = b[LastCycleTime];
	const nano_t end = get_time();
	const nano_t next = last + Period;

	//Wait until next cycle
	while (get_time() < next)
	{
		if constexpr (!Spin)
			sleep_until(next);
	}

	//Get wakeup time
	const nano_t wakeup = get_time();
	const nano_t cycle_time = wakeup / Period * Period;
	b[CycleTime] = cycle_time;
	// ...
}
```

What maps the memory behind a triple buffer, `src/core/Shm.cpp`:

```cpp
bool Shm::TripleBuffer::init(const char* const service, const size_t size)
{
	// ...
	const int length = snprintf(path, sizeof(path), "/control.%s", service);
	// ...
	const int file = shm_open(path, O_CREAT | O_RDWR, 0600);
	// ...
	if (flock(file, LOCK_EX) == 0)
	{
		if (ftruncate(file, bytes) == 0)
			mapped = mmap(nullptr, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, file, 0);
		// ...
		flock(file, LOCK_UN);
	}
	// ...
}
```

An engine's board, and a block that calls it:

```cpp
// src_falcon/boards/Engine.h
namespace EngineBoard
{
	struct inputs_t
	{
		float pressure;
		float gimbal;
	};

	struct outputs_t
	{
		bool valve;
		bool igniter;
		float throttle;
		float gimbal;
	};

	inline bool read(inputs_t& in)
	{
		return SimLink::receive(in);
	}

	inline bool write(const outputs_t& out)
	{
		return SimLink::send(out);
	}
}

// src_falcon/blocks/engine/EngineRead.h
void dispatch(const nano_t time)
{
	T_Blackboard& b = *blackboard;
	//What it last read stands until the board has something new.
	EngineBoard::inputs_t read;
	if (!EngineBoard::read(read))
		return;

	b[chamber_pressure] = read.pressure;
	b[gimbal_position] = read.gimbal;
}
```

The link every board uses, `src_falcon/boards/SimLink.h`. A datagram to the sim is the node's name, then what its board drives:

```cpp
inline bool send(const void* const data, const size_t size)
{
	const int fd = open();
	if (fd < 0 || size > max_size - name_size)
		return false;

	//The name, and zeros to the end of its place.
	uint8_t frame[max_size] = {};
	memcpy(frame, node_name, strnlen(node_name, name_size - 1));
	memcpy(&frame[name_size], data, size);
	return ::send(fd, frame, name_size + size, 0) == static_cast<ssize_t>(name_size + size);
}
```

The sim's board is built from the others, each board's outputs its inputs. Its node runs `SimRead`, the physics blocks `Actuators`, `Engines` and `Vehicle`, then `SimWrite`:

```cpp
// src_falcon/boards/Sim.h
struct inputs_t
{
	EngineBoard::outputs_t engine[engines];
	FinBoard::outputs_t fin[fins];
	GncBoard::outputs_t gnc[stages];
	BoostMechBoard::outputs_t boost_mech;
	UpperMechBoard::outputs_t upper_mech;
	AftsBoard::outputs_t afts[stages];
	PadBoard::outputs_t pad;
};
```

The build's part, in `falcon.sh`: one compile for each node, of its one generated source and the sources of `src/core`, with the folder above the model on the include path so that a block's header is found by its path:

```sh
"${CXX:-g++}" -std=c++20 -fno-exceptions -fno-rtti -O1 -g -Wall ${CXXFLAGS:-} -I"$(dirname "$model")" -Isrc -I$gen $gen/$node.cpp src/core/*.cpp -o $exe/$node &
```
