#pragma once

#include "core_s/StaticBlackboard.h"
#include "core/time.h"
#include <cstdio>

/*
 * Static Watch. Prints each of its bool devices when it changes, with the node's name and the seconds since the
 * first dispatch.
 */
template <typename T_Blackboard, static_name_t... Names>
class StaticWatch
{
public:
	constexpr StaticWatch() :
		blackboard(),
		node(),
		start(),
		started(),
		last()
	{

	}

	bool init(const T_Blackboard& blackboard, const char* const node)
	{
		this->blackboard = &blackboard;
		this->node = node;
		return true;
	}

	void dispatch(const nano_t time)
	{
		if (!started)
		{
			start = time;
			started = true;
		}

		size_t index = 0;
		(report<Names>(time, last[index++]), ...);
	}

private:
	template <static_name_t Name>
	void report(const nano_t time, bool& was)
	{
		const bool is = blackboard->template get<Name>();
		if (is == was)
			return;

		was = is;
		printf("%s T+%6.2f %s = %s\n", node, static_cast<double>(time - start) / 1000000000, Name.value, is ? "true" : "false");
		fflush(stdout);
	}

	const T_Blackboard* blackboard;
	const char* node;
	nano_t start;
	bool started;
	bool last[sizeof...(Names) + 1];
};

/*
 * Static State Watch. Prints a state machine's state, by name, when it changes.
 */
template <typename T_Blackboard, static_name_t State>
class StaticStateWatch
{
public:
	constexpr StaticStateWatch() :
		blackboard(),
		node(),
		machine(),
		names(),
		count(),
		start(),
		started(),
		last()
	{

	}

	bool init(const T_Blackboard& blackboard, const char* const node, const char* const machine, const char* const* const names, const size_t count)
	{
		this->blackboard = &blackboard;
		this->node = node;
		this->machine = machine;
		this->names = names;
		this->count = count;
		return true;
	}

	void dispatch(const nano_t time)
	{
		if (!started)
			start = time;

		const uint32_t state = static_cast<uint32_t>(blackboard->template get<State>());
		if (started && state == last)
			return;

		started = true;
		last = state;
		printf("%s T+%6.2f %s: %s\n", node, static_cast<double>(time - start) / 1000000000, machine, state < count ? names[state] : "?");
		fflush(stdout);
	}

private:
	const T_Blackboard* blackboard;
	const char* node;
	const char* machine;
	const char* const* names;
	size_t count;
	nano_t start;
	bool started;
	uint32_t last;
};
