#pragma once

#include "core_s/StaticPort.h"
#include "core/time.h"
#include "src_stress/boards/Sim.h"

namespace Block
{
	/*
	 * SimRead. Reads the sim's board: what every other node's board drives.
	 */
	template <typename T_Blackboard, typename T_Params, typename T_Input, typename T_Output, typename T_State>
	class SimRead
	{
		//Its tokens: one for each param and port SimRead_block.yaml lists.
		#include "nodes/sim/blocks/SimRead_tokens.h"

	public:
		constexpr SimRead() :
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
			SimBoard::inputs_t read;
			if (!SimBoard::read(read))
				return;

			for (int i = 0; i < SimBoard::engines; i++)
			{
				b[act_engine_valve[i]] = read.engine[i].valve;
				b[act_engine_igniter[i]] = read.engine[i].igniter;
				b[act_engine_throttle[i]] = read.engine[i].throttle;
				b[act_engine_gimbal[i]] = read.engine[i].gimbal;
			}
			for (int i = 0; i < SimBoard::fins; i++)
			{
				b[act_fin_deploy[i]] = read.fin[i].deploy;
				b[act_fin_angle[2 * i]] = read.fin[i].angle[0];
				b[act_fin_angle[2 * i + 1]] = read.fin[i].angle[1];
			}
			for (int i = 0; i < SimBoard::stages; i++)
			{
				b[act_rcs[i]] = read.gnc[i].rcs;
				b[act_destruct[i]] = read.afts[i].destruct;
			}
			for (int i = 0; i < SimBoard::cores; i++)
			{
				b[act_separate[i]] = read.boost_mech[i].separate;
				b[act_legs[i]] = read.boost_mech[i].legs;
			}
			b[act_fairing] = read.upper_mech.jettison;
			b[act_release] = read.pad.release;
		}

	private:
		T_Blackboard* blackboard;
	};
}
