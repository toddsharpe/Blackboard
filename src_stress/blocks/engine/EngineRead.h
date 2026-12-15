#pragma once

#include "core_s/StaticPort.h"
#include "core/time.h"
#include "src_stress/boards/Engine.h"

namespace Block
{
	/*
	 * EngineRead. Reads an engine controller's board: the chamber's pressure and where the gimbal is.
	 */
	template <typename T_Blackboard, typename T_Params, typename T_Input, typename T_Output, typename T_State>
	class EngineRead
	{
		//Its tokens: one for each param and port EngineRead_block.yaml lists.
		#include "blocks/engine/EngineRead_tokens.h"

	public:
		constexpr EngineRead() :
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
			//What it last read stands until the board has something new.
			EngineBoard::inputs_t read;
			if (!EngineBoard::read(read))
				return;

			b[chamber_pressure] = read.pressure;
			b[gimbal_position] = read.gimbal;
		}

	private:
		T_Blackboard* blackboard;
	};
}
