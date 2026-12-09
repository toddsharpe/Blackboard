#pragma once

#include "Blackboard.h"
#include <cstdint>

/*
 * Cycle Metrics.
 *
 * A loop's health under Cycle, for telemetry: the time each cycle runs at, its wakeup quantized to the period, the
 * cycles skipped since the first, and the longest any cycle has taken. Times are in the loop's clock units, the
 * period's, which the loop passes in.
 */
class CycleMetrics
{
public:
	constexpr CycleMetrics(const uint64_t period) :
		m_period(period),
		m_controlTime(),
		m_skippedCycles(),
		m_maxCycleTime(),
		m_started(),
		m_previous(),
		m_start(),
		m_skipped(),
		m_max()
	{

	}

	bool Register(const BlackboardBuilder& builder)
	{
		if (m_period == 0)
			return false;

		const BlackboardBuilder cycle = builder.SubBuilder("Cycle");
		return cycle.Add("ControlTime", m_controlTime)
			&& cycle.Add("SkippedCycles", m_skippedCycles)
			&& cycle.Add("MaxCycleTime", m_maxCycleTime);
	}

	//At wakeup: the cycle runs at the period its wakeup falls in, and each period between it and the last cycle's was skipped.
	void Start(const BlackboardView& view, const uint64_t now)
	{
		const uint64_t controlTime = now - now % m_period;
		if (m_started && controlTime > m_previous + m_period)
		{
			m_skipped += static_cast<uint32_t>((controlTime - m_previous) / m_period - 1);
			view.Set(m_skippedCycles, m_skipped);
		}
		m_started = true;
		m_previous = controlTime;
		m_start = now;

		view.Set(m_controlTime, controlTime);
	}

	//When the cycle's work is done: how long it took from its wakeup.
	void Stop(const BlackboardView& view, const uint64_t now)
	{
		const uint64_t cycleTime = now - m_start;
		if (cycleTime > m_max)
		{
			m_max = cycleTime;
			view.Set(m_maxCycleTime, m_max);
		}
	}

private:
	const uint64_t m_period;

	Output<uint64_t> m_controlTime;
	Output<uint32_t> m_skippedCycles;
	Output<uint64_t> m_maxCycleTime;

	bool m_started;
	uint64_t m_previous;
	uint64_t m_start;
	uint32_t m_skipped;
	uint64_t m_max;
};
