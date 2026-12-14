#include "core_rt/Alarms.h"
#include "core_rt/Blackboard.h"
#include "core_rt/CmdReceiver.h"
#include "core_rt/ShareReceiver.h"
#include "core_rt/ShareSender.h"
#include "src/test/unit_test.h"

bool blackboard_tests()
{
	BlackboardStore values;
	BlackboardBuilder root(values);
	Blackboard blackboard = root.blackboard();

	// Uint16
	{
		Output<uint16_t> o;
		UT_ASSERT(root.add("Test_u16", o, 5));

		Input<uint16_t> i;
		UT_ASSERT(root.get("Test_u16", i));
		UT_ASSERT(blackboard.get(i) == 5);
	}

	// Uint32
	{
		output_token_t o(TypeCode::u32);
		UT_ASSERT(root.add("Test_u32", o));
		blackboard.set<uint32_t>(o, 5);

		Input<uint32_t> i;
		UT_ASSERT(root.get("Test_u32", i));
		UT_ASSERT(blackboard.get(i) == 5);
	}

	{
		Output<uint8_t> o;
		UT_ASSERT(root.add("Test_u8", o, 5));
		blackboard.set(o, 4);
		blackboard[o] = 3;

		Input<uint8_t> i;
		UT_ASSERT(root.get("Test_u8", i));
		UT_ASSERT(blackboard.get(i) == 3);
		UT_ASSERT(blackboard[i] == 3);
	}

	// Share Receiver
	{
		ShareReceiver receiver("src/test/receiver.share");
		UT_ASSERT(receiver.init(root));
		receiver.dispatch(0);

		// Its devices are on the blackboard, as the types the file gives them.
		Input<float> thrust;
		UT_ASSERT(root.get("Remote.Thrust", thrust));
		Input<bool> armed;
		UT_ASSERT(root.get("Remote.Armed", armed));
		Input<uint32_t> count;
		UT_ASSERT(root.get("Remote.Count", count));
		Input<uint32_t> wrong;
		UT_ASSERT(!root.get("Remote.Thrust", wrong));

		UT_ASSERT(blackboard.set<float>(blackboard_id("Remote.Thrust"), 2.5f));
		UT_ASSERT(blackboard.get(thrust) == 2.5f);
	}

	// Share Sender
	{
		ShareSender sender("src/test/sender.share");
		UT_ASSERT(sender.init(root));
		sender.dispatch(0);
	}

	// Cmd Receiver: its mock command sets Mock.Device (u32) to 5.
	{
		Output<uint32_t> device;
		UT_ASSERT(root.add("Mock.Device", device, 1));
		Output<uint32_t> other;
		UT_ASSERT(root.add("Mock.Other", other, 1));

		Input<uint32_t> device_in;
		UT_ASSERT(root.get("Mock.Device", device_in));
		Input<uint32_t> other_in;
		UT_ASSERT(root.get("Mock.Other", other_in));

		CmdReceiver receiver;
		UT_ASSERT(receiver.init(root));

		// Nothing happens until dispatch.
		UT_ASSERT(blackboard.get(device_in) == 1);

		receiver.dispatch(0);
		UT_ASSERT(blackboard.get(device_in) == 5);
		UT_ASSERT(blackboard.get(other_in) == 1);

		// Each dispatch sets it again.
		blackboard.set(device, 9);
		receiver.dispatch(1);
		UT_ASSERT(blackboard.get(device_in) == 5);
		UT_ASSERT(blackboard.get(other_in) == 1);
	}

	// Cmd Receiver from a sub builder: the command goes by the device's full name.
	{
		Input<uint32_t> device_in;
		UT_ASSERT(root.get("Mock.Device", device_in));
		UT_ASSERT(blackboard.set<uint32_t>(blackboard_id("Mock.Device"), 9));

		CmdReceiver receiver;
		UT_ASSERT(receiver.init(root.sub_builder("Node")));
		receiver.dispatch(0);
		UT_ASSERT(blackboard.get(device_in) == 5);
	}

	// Cmd Receiver, no such device: nothing happens.
	{
		BlackboardStore other_values;
		BlackboardBuilder other_root(other_values);
		Output<uint32_t> other;
		UT_ASSERT(other_root.add("Mock.Other", other, 1));
		Input<uint32_t> other_in;
		UT_ASSERT(other_root.get("Mock.Other", other_in));

		CmdReceiver receiver;
		UT_ASSERT(receiver.init(other_root));
		receiver.dispatch(0);
		UT_ASSERT(other_root.blackboard().get(other_in) == 1);
	}

	// Cmd Receiver, device of another type: left alone.
	{
		BlackboardStore other_values;
		BlackboardBuilder other_root(other_values);
		Output<uint8_t> device;
		UT_ASSERT(other_root.add("Mock.Device", device, 1));
		Input<uint8_t> device_in;
		UT_ASSERT(other_root.get("Mock.Device", device_in));

		CmdReceiver receiver;
		UT_ASSERT(receiver.init(other_root));
		receiver.dispatch(0);
		UT_ASSERT(other_root.blackboard().get(device_in) == 1);
	}

	// Alarms: the alarms of test.alarms.
	{
		Output<float> rate;
		UT_ASSERT(root.add("Nav.Rate", rate));
		Output<float> altitude;
		UT_ASSERT(root.add("Nav.Altitude", altitude));
		Output<float> apogee;
		UT_ASSERT(root.add("Nav.Apogee", apogee));
		Output<bool> armed;
		UT_ASSERT(root.add("Nav.Armed", armed));
		Output<bool> healthy;
		UT_ASSERT(root.add("Nav.Healthy", healthy, true));

		Alarms alarms("src/test/test.alarms");
		UT_ASSERT(alarms.init(root));

		// The devices an alarm adds. The operator's ones are set by hash, as a command would.
		Input<bool> tumbling;
		UT_ASSERT(root.get("alarm.tumbling", tumbling));
		Input<bool> alarmed;
		UT_ASSERT(root.get("alarm.tumbling_alarmed", alarmed));
		Input<uint32_t> count1;
		UT_ASSERT(root.get("alarm.tumbling_1_count", count1));
		Input<uint32_t> count2;
		UT_ASSERT(root.get("alarm.tumbling_2_count", count2));
		Input<float> limit1;
		UT_ASSERT(root.get("alarm.tumbling_1_value2", limit1));
		Input<float> limit2;
		UT_ASSERT(root.get("alarm.tumbling_2_value2", limit2));
		const BlackboardID inhibit_id = blackboard_id("alarm.tumbling_inhibit");
		const BlackboardID alarmed_id = blackboard_id("alarm.tumbling_alarmed");
		const BlackboardID limit1_id = blackboard_id("alarm.tumbling_1_value2");

		UT_ASSERT(blackboard.get(limit1) == 25.0f);
		UT_ASSERT(blackboard.get(limit2) == -25.0f);

		// Persistence: Nav.Rate over 25.0 trips it on the third cycle in a row.
		blackboard.set(rate, 30.0f);
		alarms.dispatch(0);
		alarms.dispatch(0);
		UT_ASSERT(!blackboard.get(tumbling));
		UT_ASSERT(blackboard.get(count1) == 2);
		alarms.dispatch(0);
		UT_ASSERT(blackboard.get(tumbling));
		UT_ASSERT(blackboard.get(alarmed));
		alarms.dispatch(0);
		UT_ASSERT(blackboard.get(count1) == 3);

		// It clears at once. The latch stays until it is reset.
		blackboard.set(rate, 0.0f);
		alarms.dispatch(0);
		UT_ASSERT(!blackboard.get(tumbling));
		UT_ASSERT(blackboard.get(count1) == 0);
		UT_ASSERT(blackboard.get(alarmed));
		UT_ASSERT(blackboard.set<bool>(alarmed_id, false));
		alarms.dispatch(0);
		UT_ASSERT(!blackboard.get(alarmed));

		// A broken run starts over.
		blackboard.set(rate, 30.0f);
		alarms.dispatch(0);
		alarms.dispatch(0);
		blackboard.set(rate, 0.0f);
		alarms.dispatch(0);
		blackboard.set(rate, 30.0f);
		alarms.dispatch(0);
		alarms.dispatch(0);
		UT_ASSERT(!blackboard.get(tumbling));

		// when_1: the other condition alone, Nav.Rate under -25.0.
		blackboard.set(rate, -30.0f);
		alarms.dispatch(0);
		alarms.dispatch(0);
		UT_ASSERT(!blackboard.get(tumbling));
		alarms.dispatch(0);
		UT_ASSERT(blackboard.get(tumbling));
		UT_ASSERT(blackboard.get(count1) == 0);
		UT_ASSERT(blackboard.get(count2) == 3);

		// A reset doesn't hold while the alarm is true.
		UT_ASSERT(blackboard.set<bool>(alarmed_id, false));
		alarms.dispatch(0);
		UT_ASSERT(blackboard.get(alarmed));

		// Inhibited: held false and not latched, while the count keeps running.
		UT_ASSERT(blackboard.set<bool>(inhibit_id, true));
		alarms.dispatch(0);
		UT_ASSERT(!blackboard.get(tumbling));
		UT_ASSERT(blackboard.get(count2) == 3);
		UT_ASSERT(blackboard.set<bool>(alarmed_id, false));
		alarms.dispatch(0);
		UT_ASSERT(!blackboard.get(alarmed));

		// Back at once when the inhibit is lifted.
		UT_ASSERT(blackboard.set<bool>(inhibit_id, false));
		alarms.dispatch(0);
		UT_ASSERT(blackboard.get(tumbling));
		UT_ASSERT(blackboard.get(alarmed));

		// A changed limit.
		UT_ASSERT(blackboard.set<float>(limit1_id, 50.0f));
		blackboard.set(rate, 30.0f);
		alarms.dispatch(0);
		alarms.dispatch(0);
		alarms.dispatch(0);
		UT_ASSERT(!blackboard.get(tumbling));
		blackboard.set(rate, 60.0f);
		alarms.dispatch(0);
		alarms.dispatch(0);
		alarms.dispatch(0);
		UT_ASSERT(blackboard.get(tumbling));

		// falling: two devices compared, for 2 cycles.
		Input<bool> falling;
		UT_ASSERT(root.get("alarm.falling", falling));
		UT_ASSERT(!blackboard.get(falling));
		blackboard.set(apogee, 100.0f);
		blackboard.set(altitude, 90.0f);
		alarms.dispatch(0);
		UT_ASSERT(!blackboard.get(falling));
		alarms.dispatch(0);
		UT_ASSERT(blackboard.get(falling));
		blackboard.set(altitude, 100.0f);
		alarms.dispatch(0);
		UT_ASSERT(!blackboard.get(falling));

		// armed_unhealthy: when_all of two bools, no persistence.
		Input<bool> unhealthy;
		UT_ASSERT(root.get("alarm.armed_unhealthy", unhealthy));
		UT_ASSERT(!blackboard.get(unhealthy));
		blackboard.set(armed, true);
		alarms.dispatch(0);
		UT_ASSERT(!blackboard.get(unhealthy));
		blackboard.set(healthy, false);
		alarms.dispatch(0);
		UT_ASSERT(blackboard.get(unhealthy));
		blackboard.set(armed, false);
		alarms.dispatch(0);
		UT_ASSERT(!blackboard.get(unhealthy));
	}

	return true;
}
