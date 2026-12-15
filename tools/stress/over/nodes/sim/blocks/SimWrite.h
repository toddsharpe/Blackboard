#pragma once

#include "core_s/StaticPort.h"
#include "core/time.h"
#include "src_falcon/boards/Sim.h"

namespace Block
{
	/*
	 * SimWrite. Drives the sim's board: what every other node's board senses of the rocket.
	 */
	template <typename T_Blackboard, typename T_Params, typename T_Input, typename T_Output, typename T_State>
	class SimWrite
	{
		//Its tokens: one for each param and port SimWrite_block.yaml lists.
		#include "nodes/sim/blocks/SimWrite_tokens.h"

	public:
		constexpr SimWrite() :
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
			SimBoard::outputs_t write = {};

			//An engine's chamber pressure is its thrust as a share of full thrust.
			for (int i = 0; i < SimBoard::engines; i++)
			{
				const float full = i >= SimBoard::merlins ? VacuumThrust : MerlinThrust;
				write.engine[i] = { ChamberPressure * b[engine_thrust[i]] / full, b[engine_gimbal[i]] };
			}
			for (int i = 0; i < SimBoard::fins; i++)
				write.fin[i] = { { b[fin_angle[2 * i]], b[fin_angle[2 * i + 1]] }, b[fin_deployed[i]] };

			//Each stage's flight termination system senses, of where the stage is, what its guidance does.
			for (int i = 0; i < SimBoard::cores; i++)
			{
				write.gnc[i] = { static_cast<float>(b[core_x[i]]), static_cast<float>(b[core_z[i]]), static_cast<float>(b[core_vx[i]]), static_cast<float>(b[core_vz[i]]),
					static_cast<float>(b[core_pitch[i]]), static_cast<float>(b[core_rate[i]]), b[core_accel[i]], static_cast<float>(b[core_prop[i]]) };
				write.boost_mech[i] = { b[flag_separated], b[legs_down[i]], b[core_landed[i]] };
			}

			//The upper stage's guidance senses the propellant each of its engines has left.
			write.gnc[SimBoard::cores] = { static_cast<float>(b[s2_x]), static_cast<float>(b[s2_z]), static_cast<float>(b[s2_vx]), static_cast<float>(b[s2_vz]),
				static_cast<float>(b[s2_pitch]), static_cast<float>(b[s2_rate]), b[s2_accel], static_cast<float>(b[s2_prop] / SimBoard::cores) };
			for (int i = 0; i < SimBoard::stages; i++)
				write.afts[i] = { write.gnc[i].z, write.gnc[i].vz, write.gnc[i].pitch, write.gnc[i].rate, write.gnc[i].accel };
			write.upper_mech = { b[flag_fairing] };
			write.pad = { b[flag_released] };
			SimBoard::write(write);
		}

	private:
		T_Blackboard* blackboard;
	};
}
