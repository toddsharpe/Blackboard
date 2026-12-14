#pragma once

#include "core_s/StaticPort.h"
#include "core/time.h"

namespace Block
{
	/*
	 * Mux. One of two values: Value2 while Select is true, Value1 otherwise.
	 *
	 * A node runs one right after whatever writes a value an operator may override. Value1 is what was computed,
	 * Value2 the operator's value, Select whether the operator's is used, and Value what every reader sees.
	 */
	template <typename T_Blackboard, typename T_Params, typename T_Input, typename T_Output, typename T_State>
	class Mux
	{
		//The type it muxes, which is whatever Value is.
		using T = port_type_t<T_Output::Value>;

		//Its tokens: one for each param and port Mux_block.yaml lists.
		#include "blocks/Mux_tokens.h"

	public:
		constexpr Mux() :
			blackboard()
		{

		}

		bool init(T_Blackboard& blackboard)
		{
			//The value is right before the first cycle reads it.
			this->blackboard = &blackboard;
			dispatch(0);
			return true;
		}

		void dispatch(const nano_t time)
		{
			T_Blackboard& b = *blackboard;
			b[Value] = b[Select] ? b[Value2] : b[Value1];
		}

	private:
		T_Blackboard* blackboard;
	};
}
