#pragma once

#include "core_s/StaticPort.h"
#include "core/time.h"

namespace Block
{
	/*
	 * Pick. One value under another name: Out is In. A node whose instances each follow a different device has one
	 * of these, and the vehicle's file binds each instance's In.
	 */
	template <typename T_Blackboard, typename T_Params, typename T_Input, typename T_Output, typename T_State>
	class Pick
	{
		//The type it carries, which is whatever Out is.
		using T = port_type_t<T_Output::Out>;

		//Its tokens: one for each param and port Pick_block.yaml lists.
		#include "blocks/Pick_tokens.h"

	public:
		constexpr Pick() :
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
			b[Out] = b[In];
		}

	private:
		T_Blackboard* blackboard;
	};
}
