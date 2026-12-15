#pragma once

#include "core_s/StaticPort.h"
#include "core/time.h"
#include "src_stress/boards/Engine.h"

namespace Block
{
	/*
	 * EngineWrite. Drives an engine controller's board: the valve, the igniter, the throttle and the gimbal.
	 */
	template <typename T_Blackboard, typename T_Params, typename T_Input, typename T_Output, typename T_State>
	class EngineWrite
	{
		//Its tokens: one for each param and port EngineWrite_block.yaml lists.
		#include "blocks/engine/EngineWrite_tokens.h"

	public:
		constexpr EngineWrite() :
			blackboard()
		{

		}

		bool init(T_Blackboard& blackboard)
		{
			//Everything off until the first cycle says otherwise.
			this->blackboard = &blackboard;
			EngineBoard::write({});
			return true;
		}

		void dispatch(const nano_t time)
		{
			T_Blackboard& b = *blackboard;
			EngineBoard::write({ b[Valve], b[Igniter], b[Throttle], b[Gimbal] });
		}

	private:
		T_Blackboard* blackboard;
	};
}
