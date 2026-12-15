#include "core/time.h"
#include "core_s/StaticAlarms.h"
#include "core_s/StaticBlackboard.h"
#include "core_s/StaticCmdReceiver.h"
#include "core_s/StaticPort.h"
#include "core_s/StaticSchedule.h"
#include "core_s/StaticShareReceiver.h"
#include "core_s/StaticShareSender.h"
#include "core_s/StaticStateMachine.h"
#include "src/test/unit_test.h"
#include <iterator>

// The blackboard these tests run on: a few devices of each kind they need, and the devices of the alarms below.
using TestState = StaticBlackboard<
	static_key_t<"Test_u16", uint16_t>,
	static_key_t<"Test_u32", uint32_t>,
	static_key_t<"Test_u8", uint8_t>,
	static_key_t<"Remote.Thrust", float>,
	static_key_t<"Remote.Armed", bool>,
	static_key_t<"Remote.Count", uint32_t>,
	static_key_t<"Mock.Device", uint32_t>,
	static_key_t<"Nav.Rate", float>,
	static_key_t<"Nav.Altitude", float>,
	static_key_t<"Nav.Apogee", float>,
	static_key_t<"Nav.Armed", bool>,
	static_key_t<"Nav.Healthy", bool>,
	static_key_t<"alarm.tumbling", bool>,
	static_key_t<"alarm.tumbling_inhibit", bool>,
	static_key_t<"alarm.tumbling_alarmed", bool>,
	static_key_t<"alarm.tumbling_1_value2", float, float{25.0}>,
	static_key_t<"alarm.tumbling_1_count", uint32_t>,
	static_key_t<"alarm.tumbling_2_value2", float, float{-25.0}>,
	static_key_t<"alarm.tumbling_2_count", uint32_t>,
	static_key_t<"alarm.falling", bool>,
	static_key_t<"alarm.falling_inhibit", bool>,
	static_key_t<"alarm.falling_alarmed", bool>,
	static_key_t<"alarm.falling_1_count", uint32_t>,
	static_key_t<"alarm.armed_unhealthy", bool>,
	static_key_t<"alarm.armed_unhealthy_inhibit", bool>,
	static_key_t<"alarm.armed_unhealthy_alarmed", bool>,
	static_key_t<"alarm.armed_unhealthy_1_value2", bool, true>,
	static_key_t<"alarm.armed_unhealthy_2_value2", bool, false>>;

// A share it sends, and one it receives with no receipt kept.
using TestShareSender = StaticShareSender<TestState,
	static_key_t<"Test_u16", uint16_t>,
	static_key_t<"Test_u32", uint32_t>,
	static_key_t<"Test_u8", uint8_t>>;

using TestShareReceiver = StaticShareReceiver<TestState,
	static_no_receipt_t,
	static_key_t<"Remote.Thrust", float>,
	static_key_t<"Remote.Armed", bool>,
	static_key_t<"Remote.Count", uint32_t>>;

// Its alarms. tumbling: the rate past 25 either way, for three cycles. falling: the altitude under the apogee, for
// two. armed_unhealthy: armed and not healthy, at once.
using TestAlarms = StaticAlarms<TestState,
	static_alarm_t<"alarm.tumbling", "alarm.tumbling_inhibit", "alarm.tumbling_alarmed", AlarmWhen::one,
		static_condition_t<"Nav.Rate", AlarmOp::gt, "alarm.tumbling_1_value2", 3, "alarm.tumbling_1_count">,
		static_condition_t<"Nav.Rate", AlarmOp::lt, "alarm.tumbling_2_value2", 3, "alarm.tumbling_2_count">>,
	static_alarm_t<"alarm.falling", "alarm.falling_inhibit", "alarm.falling_alarmed", AlarmWhen::all,
		static_condition_t<"Nav.Altitude", AlarmOp::lt, "Nav.Apogee", 2, "alarm.falling_1_count">>,
	static_alarm_t<"alarm.armed_unhealthy", "alarm.armed_unhealthy_inhibit", "alarm.armed_unhealthy_alarmed", AlarmWhen::all,
		static_condition_t<"Nav.Armed", AlarmOp::eq, "alarm.armed_unhealthy_1_value2">,
		static_condition_t<"Nav.Healthy", AlarmOp::eq, "alarm.armed_unhealthy_2_value2">>>;

// An engine controller's machine, as tables: Off, Startup, Running, Shutdown, Fault.
using EngineState = StaticBlackboard<
	static_key_t<"cmd.run", bool>,
	static_key_t<"chamber.lit", bool>,
	static_key_t<"engine.current_state", uint32_t>,
	static_key_t<"engine.previous_state", uint32_t>,
	static_key_t<"engine.pending", uint32_t>,
	static_key_t<"engine.tick", uint32_t>,
	static_key_t<"engine.state_entry_time", int64_t>,
	static_key_t<"engine.valve", bool>,
	static_key_t<"engine.running", bool>>;

enum { Off, Startup, Running, Shutdown, Fault };
enum { NoCmd, START, LIT, STOP, FLAMEOUT, NOLIGHT, DONE };

static constexpr static_trigger_t<EngineState> engine_triggers[] =
{
	{ START, [](const EngineState& b) { return b.get<"cmd.run">() == true; } },
	{ LIT, [](const EngineState& b) { return b.get<"chamber.lit">() == true; } },
	{ STOP, [](const EngineState& b) { return b.get<"cmd.run">() == false; } },
	{ FLAMEOUT, [](const EngineState& b) { return b.get<"chamber.lit">() == false; } },
};
static constexpr static_transition_t engine_transitions[] =
{
	{ Off, START, Startup },
	{ Startup, LIT, Running },
	{ Startup, STOP, Shutdown },
	{ Startup, NOLIGHT, Fault },
	{ Running, STOP, Shutdown },
	{ Running, FLAMEOUT, Fault },
	{ Shutdown, DONE, Off },
};
static constexpr static_step_t<EngineState> engine_steps[] =
{
	{ Off, 0, [](EngineState& b) { b.set<"engine.valve">(false); }, NoCmd },
	{ Startup, 0, [](EngineState& b) { b.set<"engine.valve">(true); }, NoCmd },
	{ Startup, 5, nullptr, NOLIGHT },
	{ Shutdown, 0, [](EngineState& b) { b.set<"engine.valve">(false); }, NoCmd },
	{ Shutdown, 3, nullptr, DONE },
	{ Fault, 0, [](EngineState& b) { b.set<"engine.valve">(false); }, NoCmd },
};
static constexpr static_machine_t<EngineState> engine_machine =
{
	engine_triggers, std::size(engine_triggers),
	engine_transitions, std::size(engine_transitions),
	engine_steps, std::size(engine_steps),
	[](EngineState& b, const uint32_t state) { b.set<"engine.running">(state == Running); }
};

// A block as a node's program writes one: four structs of what it is bound to, and a class that names what it takes
// from them as tokens. While it is active it climbs a step each cycle, and marks two heights above where it is.
struct climb_params_t
{
	static constexpr float Step = 2.0f;
};
struct climb_input_t
{
	static constexpr static_port_t<const bool, "Nav.Armed"> Active = {};
	static constexpr static_constant_t<float> Gain = { 1.5f };
};
struct climb_output_t
{
	static constexpr static_port_t<float, "Nav.Altitude"> Altitude = {};
	static constexpr static_ports_t<float, "Nav.Rate", "Nav.Apogee"> Marks = {};
};

template <typename T_Blackboard, typename T_Params, typename T_Input, typename T_Output, typename T_State>
class Climb
{
	static constexpr auto Step = static_param<float>(T_Params::Step);
	static constexpr auto Active = static_input<bool>(T_Input::Active);
	static constexpr auto Gain = static_input<float>(T_Input::Gain);
	static constexpr auto Altitude = static_output<float>(T_Output::Altitude);
	static constexpr auto Marks = static_outputs<float, 2>(T_Output::Marks);

public:
	constexpr Climb() :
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
			return;

		b[Altitude] += Step * b[Gain];
		for (size_t i = 0; i < Marks.count; i++)
			b[Marks[i]] = b[Altitude] + static_cast<float>(i + 1);
	}

private:
	T_Blackboard* blackboard;
};

// What a blackboard gives for a port, as a type.
template <typename T_Blackboard, auto Port>
using T_Given = decltype(std::declval<T_Blackboard&>()[Port]);

// An input can be read and not written, whether it is bound to a device, to a value or to an array. An output and a
// state can be written.
static constexpr static_ports_t<const float, "Nav.Rate", "Nav.Apogee"> climb_heights = {};
static_assert(std::is_same_v<T_Given<TestState, climb_input_t::Active>, const bool&>);
static_assert(!std::is_assignable_v<T_Given<TestState, climb_input_t::Active>, bool>);
static_assert(!std::is_assignable_v<T_Given<TestState, climb_input_t::Gain>, float>);
static_assert(!std::is_assignable_v<T_Given<TestState, climb_heights[1]>, float>);
static_assert(std::is_same_v<T_Given<TestState, climb_output_t::Altitude>, float&>);
static_assert(std::is_assignable_v<T_Given<TestState, climb_output_t::Altitude>, float>);
static_assert(std::is_assignable_v<T_Given<TestState, climb_output_t::Marks[1]>, float>);

// A token is the port it is made from, and a param the value.
static_assert(std::is_same_v<decltype(static_input<bool>(climb_input_t::Active)), static_port_t<const bool, "Nav.Armed">>);
static_assert(std::is_same_v<decltype(static_output<float>(climb_output_t::Altitude)), static_port_t<float, "Nav.Altitude">>);
static_assert(static_inputs<float>(climb_heights).count == 2 && static_inputs<float, 2>(climb_heights).count == 2);
static_assert(static_param<float>(climb_params_t::Step) == 2.0f);

// An array's value is named by the array's name and its index, and its id is the hash of that name.
static_assert(static_element_id("Tank.Level", 0) == blackboard_id("Tank.Level[0]"));
static_assert(static_element_id("Tank.Level", 12) == blackboard_id("Tank.Level[12]"));
static_assert(static_array_t<"Tank.Level", float, 3>::ids[2] == blackboard_id("Tank.Level[2]"));

// Two keys of one name are told apart from keys that only look alike, wherever in the list they stand.
static_assert(static_keys_unique<static_key_t<"A", bool>, static_key_t<"B", bool>, static_array_t<"C", float, 3>>());
static_assert(!static_keys_unique<static_key_t<"A", bool>, static_key_t<"B", bool>, static_key_t<"A", float>>());
static_assert(!static_keys_unique<static_key_t<"C[1]", bool>, static_key_t<"B", bool>, static_array_t<"C", float, 3>>());

// A frame every 40, 10 into it, on a cycle of 10: due on its instant and on no other cycle.
static_assert(!static_schedule_t<10, 40, 10>::due(40) && static_schedule_t<10, 40, 10>::due(50));
static_assert(!static_schedule_t<10, 40, 10>::due(60) && static_schedule_t<10, 40, 10>::due(90));

// Its receiver takes it as often, at the start of each period.
static_assert(static_schedule_t<10, 40, 0>::due(40) && !static_schedule_t<10, 40, 0>::due(50) && static_schedule_t<10, 40, 0>::due(80));

bool static_blackboard_tests()
{
	TestState blackboard;

	// Uint16
	{
		UT_ASSERT(blackboard.get<"Test_u16">() == 0);
		blackboard.set<"Test_u16">(5);
		UT_ASSERT(blackboard.get<"Test_u16">() == 5);
	}

	// Uint32, by id
	{
		UT_ASSERT(blackboard.set<uint32_t>(blackboard_id("Test_u32"), 5));
		UT_ASSERT(blackboard.get<"Test_u32">() == 5);

		uint32_t value = 0;
		UT_ASSERT(blackboard.get<uint32_t>(blackboard_id("Test_u32"), value));
		UT_ASSERT(value == 5);

		// Wrong type, no such device.
		UT_ASSERT(!blackboard.set<uint8_t>(blackboard_id("Test_u32"), 4));
		UT_ASSERT(!blackboard.set<uint32_t>(blackboard_id("Test_missing"), 4));
		UT_ASSERT(blackboard.get<"Test_u32">() == 5);
	}

	// Uint8
	{
		blackboard.set<"Test_u8">(4);
		blackboard.set<"Test_u8">(3);
		UT_ASSERT(blackboard.get<"Test_u8">() == 3);
		UT_ASSERT(blackboard.get<"Test_u16">() == 5);
	}

	// Initial values
	{
		StaticBlackboard<
			static_key_t<"Test_u8", uint8_t, 5>,
			static_key_t<"Test_f32", float, 1.5f>> initial;
		UT_ASSERT(initial.count == 2);
		UT_ASSERT(initial.get<"Test_u8">() == 5);
		UT_ASSERT(initial.get<"Test_f32">() == 1.5f);
	}

	// Ports: a device by the port bound to it, to read and to write
	{
		static constexpr static_port_t<uint16_t, "Test_u16"> small = {};
		static constexpr static_port_t<float, "Nav.Altitude"> altitude = {};
		UT_ASSERT(blackboard[small] == 5);
		blackboard[small] = 6;
		blackboard[small] += 2;
		UT_ASSERT(blackboard.get<"Test_u16">() == 8);
		blackboard[altitude] = 12.5f;
		UT_ASSERT(blackboard.get<"Nav.Altitude">() == 12.5f);

		// Reading needs no more than a const blackboard.
		const TestState& reader = blackboard;
		UT_ASSERT(reader[small] == 8);
		UT_ASSERT(reader[altitude] == 12.5f);
		blackboard[small] = 5;
		blackboard[altitude] = 0.0f;
	}

	// Ports: an array's elements by index, and a constant
	{
		static constexpr static_ports_t<float, "Nav.Rate", "Nav.Altitude", "Nav.Apogee"> heights = {};
		static constexpr static_constant_t<float> half = { 0.5f };
		UT_ASSERT(heights.count == 3);
		for (size_t i = 0; i < heights.count; i++)
			blackboard[heights[i]] = static_cast<float>(i) + blackboard[half];
		UT_ASSERT(blackboard.get<"Nav.Rate">() == 0.5f);
		UT_ASSERT(blackboard.get<"Nav.Altitude">() == 1.5f);
		UT_ASSERT(blackboard.get<"Nav.Apogee">() == 2.5f);
		blackboard[heights[1]] *= 2.0f;
		UT_ASSERT(blackboard.get<"Nav.Altitude">() == 3.0f);

		const TestState& reader = blackboard;
		UT_ASSERT(reader[heights[2]] == 2.5f);
		UT_ASSERT(reader[half] == 0.5f);
		for (size_t i = 0; i < heights.count; i++)
			blackboard[heights[i]] = 0.0f;
	}

	// Arrays: values side by side, each a device of its own by the array's name and its index
	{
		StaticBlackboard<
			static_key_t<"Before", uint8_t, 7>,
			static_array_t<"Tank.Level", float, 3>,
			static_key_t<"After", bool>,
			static_array_t<"Valve.Open", bool, 12>> tanks;
		UT_ASSERT(tanks.count == 4);

		// By name
		tanks.set<"Tank.Level[1]">(2.5f);
		UT_ASSERT(tanks.get<"Tank.Level[1]">() == 2.5f);
		UT_ASSERT(tanks.get<"Tank.Level[0]">() == 0.0f && tanks.get<"Tank.Level[2]">() == 0.0f);
		tanks.set<"Valve.Open[11]">(true);
		UT_ASSERT(tanks.get<"Valve.Open[11]">() && !tanks.get<"Valve.Open[10]">() && !tanks.get<"Valve.Open[1]">());
		UT_ASSERT(tanks.get<"Before">() == 7 && !tanks.get<"After">());

		// By id, which is the hash of the value's name. The array's own name is no device.
		UT_ASSERT(tanks.contains<float>(blackboard_id("Tank.Level[2]")));
		UT_ASSERT(!tanks.contains<float>(blackboard_id("Tank.Level[3]")));
		UT_ASSERT(!tanks.contains<float>(blackboard_id("Tank.Level")));
		UT_ASSERT(!tanks.contains<bool>(blackboard_id("Tank.Level[2]")));
		UT_ASSERT(tanks.set<float>(blackboard_id("Tank.Level[2]"), 4.5f));
		UT_ASSERT(tanks.get<"Tank.Level[2]">() == 4.5f);
		float level = 0.0f;
		UT_ASSERT(tanks.get<float>(blackboard_id("Tank.Level[1]"), level));
		UT_ASSERT(level == 2.5f);
		UT_ASSERT(!tanks.set<float>(blackboard_id("Tank.Level[3]"), 1.0f));
		UT_ASSERT(!tanks.set<bool>(blackboard_id("Tank.Level[2]"), true));
		UT_ASSERT(tanks.set<bool>(blackboard_id("Valve.Open[10]"), true));
		UT_ASSERT(tanks.get<"Valve.Open[10]">());
		UT_ASSERT(tanks.set<uint8_t>(blackboard_id("Before"), 9));
		UT_ASSERT(tanks.get<"Before">() == 9);

		// A port for one value, and an array port for the whole array, read and written by index.
		static constexpr static_port_t<float, "Tank.Level[0]"> first = {};
		static constexpr static_ports_t<float, "Tank.Level[0]", "Tank.Level[1]", "Tank.Level[2]"> levels = {};
		tanks[first] = 1.5f;
		float sum = 0.0f;
		for (size_t i = 0; i < levels.count; i++)
			sum += tanks[levels[i]];
		UT_ASSERT(sum == 8.5f);
		tanks[levels[2]] += 1.0f;
		UT_ASSERT(tanks.get<"Tank.Level[2]">() == 5.5f);

		// An array port for part of an array, and one whose devices aren't an array's values in order.
		static constexpr static_ports_t<float, "Tank.Level[1]", "Tank.Level[2]"> upper = {};
		static constexpr static_ports_t<float, "Tank.Level[2]", "Tank.Level[0]"> ends = {};
		UT_ASSERT(tanks[upper[0]] == 2.5f && tanks[upper[1]] == 5.5f);
		UT_ASSERT(tanks[ends[0]] == 5.5f && tanks[ends[1]] == 1.5f);
		tanks[upper[1]] = 6.5f;
		tanks[ends[1]] = 0.5f;
		const auto& reader = tanks;
		UT_ASSERT(reader[levels[0]] == 0.5f && reader[levels[2]] == 6.5f && reader[ends[0]] == 6.5f);
		UT_ASSERT(tanks.get<"Before">() == 9 && !tanks.get<"After">());
	}

	// A block: idle until it is active, then a step each cycle through its ports
	{
		Climb<TestState, climb_params_t, climb_input_t, climb_output_t, static_none_t> climb;
		UT_ASSERT(climb.init(blackboard));
		climb.dispatch(0);
		UT_ASSERT(blackboard.get<"Nav.Altitude">() == 0.0f);

		blackboard.set<"Nav.Armed">(true);
		climb.dispatch(0);
		climb.dispatch(0);
		UT_ASSERT(blackboard.get<"Nav.Altitude">() == 6.0f);
		UT_ASSERT(blackboard.get<"Nav.Rate">() == 7.0f);
		UT_ASSERT(blackboard.get<"Nav.Apogee">() == 8.0f);

		blackboard.set<"Nav.Armed">(false);
		blackboard.set<"Nav.Altitude">(0.0f);
		blackboard.set<"Nav.Rate">(0.0f);
		blackboard.set<"Nav.Apogee">(0.0f);
	}

	// Share Receiver
	{
		TestShareReceiver receiver;
		UT_ASSERT(receiver.init(blackboard));
		receiver.dispatch(0);

		// Its devices are on the blackboard, as the types the file gives them.
		UT_ASSERT(TestState::contains<float>(blackboard_id("Remote.Thrust")));
		UT_ASSERT(TestState::contains<bool>(blackboard_id("Remote.Armed")));
		UT_ASSERT(TestState::contains<uint32_t>(blackboard_id("Remote.Count")));
		UT_ASSERT(!TestState::contains<uint32_t>(blackboard_id("Remote.Thrust")));

		UT_ASSERT(blackboard.set<float>(blackboard_id("Remote.Thrust"), 2.5f));
		UT_ASSERT(blackboard.get<"Remote.Thrust">() == 2.5f);
	}

	// Share Sender
	{
		TestShareSender sender;
		UT_ASSERT(sender.init(blackboard));
		sender.dispatch(0);
	}

	// Cmd Receiver: its mock command sets Mock.Device (u32) to 5.
	{
		blackboard.set<"Mock.Device">(1);
		blackboard.set<"Remote.Count">(1);

		StaticCmdReceiver<TestState> receiver;
		UT_ASSERT(receiver.init(blackboard));

		// Nothing happens until dispatch.
		UT_ASSERT(blackboard.get<"Mock.Device">() == 1);

		receiver.dispatch(0);
		UT_ASSERT(blackboard.get<"Mock.Device">() == 5);
		UT_ASSERT(blackboard.get<"Remote.Count">() == 1);

		// Each dispatch sets it again.
		blackboard.set<"Mock.Device">(9);
		receiver.dispatch(1);
		UT_ASSERT(blackboard.get<"Mock.Device">() == 5);
		UT_ASSERT(blackboard.get<"Remote.Count">() == 1);
	}

	// Cmd Receiver, a device that holds an enum: a value the enum has is taken, and one past its last is refused.
	{
		static constexpr static_limit_t six[] = { { blackboard_id("Remote.Count"), 1 }, { blackboard_id("Mock.Device"), 6 } };
		static constexpr static_limit_t five[] = { { blackboard_id("Mock.Device"), 5 } };
		blackboard.set<"Mock.Device">(1);

		StaticCmdReceiver<TestState> receiver;
		UT_ASSERT(receiver.init(blackboard, six, std::size(six)));
		receiver.dispatch(0);
		UT_ASSERT(blackboard.get<"Mock.Device">() == 5);

		blackboard.set<"Mock.Device">(1);
		UT_ASSERT(receiver.init(blackboard, five, std::size(five)));
		receiver.dispatch(0);
		UT_ASSERT(blackboard.get<"Mock.Device">() == 1);
	}

	// Cmd Receiver, no such device: nothing happens.
	{
		StaticBlackboard<static_key_t<"Mock.Other", uint32_t, 1>> other;

		StaticCmdReceiver<decltype(other)> receiver;
		UT_ASSERT(receiver.init(other));
		receiver.dispatch(0);
		UT_ASSERT(other.get<"Mock.Other">() == 1);
	}

	// Cmd Receiver, device of another type: left alone.
	{
		StaticBlackboard<static_key_t<"Mock.Device", uint8_t, 1>> other;

		StaticCmdReceiver<decltype(other)> receiver;
		UT_ASSERT(receiver.init(other));
		receiver.dispatch(0);
		UT_ASSERT(other.get<"Mock.Device">() == 1);
	}

	// State machine: starts in its first state, whose time 0 entries run on the first cycle.
	{
		EngineState engine;
		StaticStateMachine<EngineState, "engine.current_state", "engine.previous_state", "engine.pending", "engine.tick", "engine.state_entry_time"> machine;
		UT_ASSERT(machine.init(engine, engine_machine));

		engine.set<"engine.valve">(true);
		machine.dispatch(10);
		UT_ASSERT(engine.get<"engine.current_state">() == Off);
		UT_ASSERT(!engine.get<"engine.valve">());
		UT_ASSERT(engine.get<"engine.tick">() == 1);

		// A trigger raises its command and the machine moves in the same cycle.
		engine.set<"cmd.run">(true);
		machine.dispatch(20);
		UT_ASSERT(engine.get<"engine.current_state">() == Startup);
		UT_ASSERT(engine.get<"engine.previous_state">() == Off);
		UT_ASSERT(engine.get<"engine.state_entry_time">() == 20);
		UT_ASSERT(engine.get<"engine.valve">());
		UT_ASSERT(engine.get<"engine.tick">() == 1);

		// Only triggers the state has a transition for are tried: FLAMEOUT holds, and Startup ignores it.
		machine.dispatch(30);
		machine.dispatch(40);
		machine.dispatch(50);
		machine.dispatch(60);
		UT_ASSERT(engine.get<"engine.current_state">() == Startup);
		UT_ASSERT(engine.get<"engine.pending">() == NoCmd);

		// A timeout is raised in one cycle and acted on in the next. While it waits, no trigger is tried.
		machine.dispatch(70);
		UT_ASSERT(engine.get<"engine.current_state">() == Startup);
		UT_ASSERT(engine.get<"engine.pending">() == NOLIGHT);
		engine.set<"chamber.lit">(true);
		machine.dispatch(80);
		UT_ASSERT(engine.get<"engine.current_state">() == Fault);
		UT_ASSERT(!engine.get<"engine.valve">());

		// A state with no transitions is never left.
		machine.dispatch(90);
		UT_ASSERT(engine.get<"engine.current_state">() == Fault);
	}

	// State machine: the first trigger listed wins, and the phase is set for the state.
	{
		EngineState engine;
		StaticStateMachine<EngineState, "engine.current_state", "engine.previous_state", "engine.pending", "engine.tick", "engine.state_entry_time"> machine;
		UT_ASSERT(machine.init(engine, engine_machine));

		engine.set<"cmd.run">(true);
		machine.dispatch(10);
		engine.set<"chamber.lit">(true);
		machine.dispatch(20);
		UT_ASSERT(engine.get<"engine.current_state">() == Running);
		UT_ASSERT(engine.get<"engine.running">());

		// STOP and FLAMEOUT both hold: STOP is listed first.
		engine.set<"cmd.run">(false);
		engine.set<"chamber.lit">(false);
		machine.dispatch(30);
		UT_ASSERT(engine.get<"engine.current_state">() == Shutdown);
		UT_ASSERT(!engine.get<"engine.running">());

		// Shutdown's timeout at its third tick, then Off the cycle after.
		machine.dispatch(40);
		machine.dispatch(50);
		machine.dispatch(60);
		UT_ASSERT(engine.get<"engine.pending">() == DONE);
		machine.dispatch(70);
		UT_ASSERT(engine.get<"engine.current_state">() == Off);
	}

	// Alarms: tumbling, falling and armed_unhealthy.
	{
		blackboard.set<"Nav.Healthy">(true);

		TestAlarms alarms;
		UT_ASSERT(alarms.init(blackboard));

		// The devices an alarm adds. The operator's ones are set by hash, as a command would.
		const BlackboardID inhibit_id = blackboard_id("alarm.tumbling_inhibit");
		const BlackboardID alarmed_id = blackboard_id("alarm.tumbling_alarmed");
		const BlackboardID limit1_id = blackboard_id("alarm.tumbling_1_value2");

		UT_ASSERT(blackboard.get<"alarm.tumbling_1_value2">() == 25.0f);
		UT_ASSERT(blackboard.get<"alarm.tumbling_2_value2">() == -25.0f);

		// Persistence: Nav.Rate over 25.0 trips it on the third cycle in a row.
		blackboard.set<"Nav.Rate">(30.0f);
		alarms.dispatch(0);
		alarms.dispatch(0);
		UT_ASSERT(!blackboard.get<"alarm.tumbling">());
		UT_ASSERT(blackboard.get<"alarm.tumbling_1_count">() == 2);
		alarms.dispatch(0);
		UT_ASSERT(blackboard.get<"alarm.tumbling">());
		UT_ASSERT(blackboard.get<"alarm.tumbling_alarmed">());
		alarms.dispatch(0);
		UT_ASSERT(blackboard.get<"alarm.tumbling_1_count">() == 3);

		// It clears at once. The latch stays until it is reset.
		blackboard.set<"Nav.Rate">(0.0f);
		alarms.dispatch(0);
		UT_ASSERT(!blackboard.get<"alarm.tumbling">());
		UT_ASSERT(blackboard.get<"alarm.tumbling_1_count">() == 0);
		UT_ASSERT(blackboard.get<"alarm.tumbling_alarmed">());
		UT_ASSERT(blackboard.set<bool>(alarmed_id, false));
		alarms.dispatch(0);
		UT_ASSERT(!blackboard.get<"alarm.tumbling_alarmed">());

		// A broken run starts over.
		blackboard.set<"Nav.Rate">(30.0f);
		alarms.dispatch(0);
		alarms.dispatch(0);
		blackboard.set<"Nav.Rate">(0.0f);
		alarms.dispatch(0);
		blackboard.set<"Nav.Rate">(30.0f);
		alarms.dispatch(0);
		alarms.dispatch(0);
		UT_ASSERT(!blackboard.get<"alarm.tumbling">());

		// when_1: the other condition alone, Nav.Rate under -25.0.
		blackboard.set<"Nav.Rate">(-30.0f);
		alarms.dispatch(0);
		alarms.dispatch(0);
		UT_ASSERT(!blackboard.get<"alarm.tumbling">());
		alarms.dispatch(0);
		UT_ASSERT(blackboard.get<"alarm.tumbling">());
		UT_ASSERT(blackboard.get<"alarm.tumbling_1_count">() == 0);
		UT_ASSERT(blackboard.get<"alarm.tumbling_2_count">() == 3);

		// A reset doesn't hold while the alarm is true.
		UT_ASSERT(blackboard.set<bool>(alarmed_id, false));
		alarms.dispatch(0);
		UT_ASSERT(blackboard.get<"alarm.tumbling_alarmed">());

		// Inhibited: held false and not latched, while the count keeps running.
		UT_ASSERT(blackboard.set<bool>(inhibit_id, true));
		alarms.dispatch(0);
		UT_ASSERT(!blackboard.get<"alarm.tumbling">());
		UT_ASSERT(blackboard.get<"alarm.tumbling_2_count">() == 3);
		UT_ASSERT(blackboard.set<bool>(alarmed_id, false));
		alarms.dispatch(0);
		UT_ASSERT(!blackboard.get<"alarm.tumbling_alarmed">());

		// Back at once when the inhibit is lifted.
		UT_ASSERT(blackboard.set<bool>(inhibit_id, false));
		alarms.dispatch(0);
		UT_ASSERT(blackboard.get<"alarm.tumbling">());
		UT_ASSERT(blackboard.get<"alarm.tumbling_alarmed">());

		// A changed limit.
		UT_ASSERT(blackboard.set<float>(limit1_id, 50.0f));
		blackboard.set<"Nav.Rate">(30.0f);
		alarms.dispatch(0);
		alarms.dispatch(0);
		alarms.dispatch(0);
		UT_ASSERT(!blackboard.get<"alarm.tumbling">());
		blackboard.set<"Nav.Rate">(60.0f);
		alarms.dispatch(0);
		alarms.dispatch(0);
		alarms.dispatch(0);
		UT_ASSERT(blackboard.get<"alarm.tumbling">());

		// falling: two devices compared, for 2 cycles.
		UT_ASSERT(!blackboard.get<"alarm.falling">());
		blackboard.set<"Nav.Apogee">(100.0f);
		blackboard.set<"Nav.Altitude">(90.0f);
		alarms.dispatch(0);
		UT_ASSERT(!blackboard.get<"alarm.falling">());
		alarms.dispatch(0);
		UT_ASSERT(blackboard.get<"alarm.falling">());
		blackboard.set<"Nav.Altitude">(100.0f);
		alarms.dispatch(0);
		UT_ASSERT(!blackboard.get<"alarm.falling">());

		// armed_unhealthy: when_all of two bools, no persistence.
		UT_ASSERT(!blackboard.get<"alarm.armed_unhealthy">());
		blackboard.set<"Nav.Armed">(true);
		alarms.dispatch(0);
		UT_ASSERT(!blackboard.get<"alarm.armed_unhealthy">());
		blackboard.set<"Nav.Healthy">(false);
		alarms.dispatch(0);
		UT_ASSERT(blackboard.get<"alarm.armed_unhealthy">());
		blackboard.set<"Nav.Armed">(false);
		alarms.dispatch(0);
		UT_ASSERT(!blackboard.get<"alarm.armed_unhealthy">());
	}

	return true;
}
