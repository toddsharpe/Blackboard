#pragma once

#include "core_s/StaticPort.h"
#include "core/time.h"
#include "src_falcon/boards/Fin.h"

namespace Block
{
	/*
	 * FinRead. Reads a grid fin controller's board: where its two fins are, and whether they are deployed.
	 */
	template <typename T_Blackboard, typename T_Params, typename T_Input, typename T_Output, typename T_State>
	class FinRead
	{
		//Its tokens: one for each param and port FinRead_block.yaml lists.
		#include "nodes/fin/blocks/FinRead_tokens.h"

	public:
		constexpr FinRead() :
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
			FinBoard::inputs_t read;
			if (!FinBoard::read(read))
				return;

			b[fin_position[0]] = read.position[0];
			b[fin_position[1]] = read.position[1];
			b[fin_deployed] = read.deployed;
		}

	private:
		T_Blackboard* blackboard;
	};
}
