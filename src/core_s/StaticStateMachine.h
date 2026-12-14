#pragma once

#include "core_s/StaticBlackboard.h"
#include "core/alarm_ops.h"
#include "core/assert.h"
#include "core/time.h"
#include <cstddef>
#include <cstdint>

/*
 * Static Trigger. Raises its command when holds says its conditions are true on the blackboard.
 */
template <typename T_Blackboard>
struct static_trigger_t
{
	uint32_t command;
	bool (*holds)(const T_Blackboard&);
};

/*
 * Static Transition. In this state, this command moves the machine to the next state.
 */
struct static_transition_t
{
	uint32_t state;
	uint32_t command;
	uint32_t next;
};

/*
 * Static Step. One entry of a state's sequence. On its tick, counted in cycles from when the state was entered, or
 * on every cycle in the state when the tick is every_tick, it sets outputs, raises a command, or both. Set may be
 * null, and the timeout no_command.
 */
template <typename T_Blackboard>
struct static_step_t
{
	static constexpr int64_t every_tick = -1;

	uint32_t state;
	int64_t tick;
	void (*set)(T_Blackboard&);
	uint32_t timeout;
};

/*
 * Static Ticks. How many cycles pass in a time, which must be a whole number of them: a step's place on its state's
 * timeline.
 */
template <nano_t Time, nano_t Cycle>
struct static_ticks_t
{
	static_assert(Cycle > 0 && Time >= 0 && Time % Cycle == 0, "StaticStateMachine: a step's time isn't a whole number of the node's cycles");

	static constexpr int64_t value = Time / Cycle;
};

/*
 * Static Machine. One state machine's tables. Phase sets the machine's phase devices for a state; it is null for a
 * machine with no phases.
 */
template <typename T_Blackboard>
struct static_machine_t
{
	//The command buffer when it is empty. A machine's own commands count from 1.
	static constexpr uint32_t no_command = 0;

	const static_trigger_t<T_Blackboard>* triggers;
	size_t trigger_count;
	const static_transition_t* transitions;
	size_t transition_count;
	const static_step_t<T_Blackboard>* steps;
	size_t step_count;
	void (*phase)(T_Blackboard&, uint32_t);
};

/*
 * Static State Machine. The same rules as Control's state machines.
 *
 * It holds one current state, moves between states on commands, and in each state sets outputs on a timeline.
 * Commands come from triggers, which watch the blackboard, and from timeouts, which a state raises after a set time.
 * The machine starts in state 0. Its own devices are template arguments:
 *
 *   Current, Previous  where it is and where it was
 *   Pending            the command buffer
 *   Tick               cycles since the state was entered
 *   EntryTime          the cycle time it was entered at
 *
 * Each cycle:
 *
 *   1. Triggers. If the command buffer is empty, the triggers are tried in order, and the first that holds puts its
 *      command in the buffer. Only triggers whose command the current state has a transition for are tried.
 *   2. Transition. If the current state has a transition for the buffered command, the machine moves, the tick goes
 *      to zero and the entry time is noted. Then the buffer is emptied.
 *   3. Phases. The phase devices are set for the current state.
 *   4. Sequence. The current state's steps for this tick run. A timeout's command waits in the buffer for the next
 *      cycle, and while it waits the triggers are not tried.
 *   5. Tick. One is added to the tick.
 */
template <typename T_Blackboard, static_name_t Current, static_name_t Previous, static_name_t Pending, static_name_t Tick, static_name_t EntryTime>
class StaticStateMachine
{
public:
	constexpr StaticStateMachine() :
		blackboard(),
		machine()
	{

	}

	bool init(T_Blackboard& blackboard, const static_machine_t<T_Blackboard>& machine)
	{
		this->blackboard = &blackboard;
		this->machine = &machine;
		return true;
	}

	void dispatch(const nano_t time)
	{
		if (blackboard == nullptr)
		{
			DebugAssert(false);
			return;
		}

		T_Blackboard& b = *blackboard;
		uint32_t current = static_cast<uint32_t>(b.template get<Current>());
		uint32_t pending = static_cast<uint32_t>(b.template get<Pending>());
		uint32_t tick = b.template get<Tick>();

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
		b.template set<Current>(static_cast<decltype(b.template get<Current>())>(current));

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
		b.template set<Pending>(static_cast<decltype(b.template get<Pending>())>(pending));
		b.template set<Tick>(tick + 1);
	}

private:
	static constexpr uint32_t no_command = static_machine_t<T_Blackboard>::no_command;

	//The state's transition for the command, if it has one.
	const static_transition_t* find(const uint32_t state, const uint32_t command) const
	{
		for (size_t i = 0; i < machine->transition_count; i++)
		{
			if (machine->transitions[i].state == state && machine->transitions[i].command == command)
				return &machine->transitions[i];
		}

		return nullptr;
	}

	T_Blackboard* blackboard;
	const static_machine_t<T_Blackboard>* machine;
};
