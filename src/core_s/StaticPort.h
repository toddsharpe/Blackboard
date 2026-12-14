#pragma once

#include "core_s/static_name.h"
#include <cstddef>
#include <type_traits>

/*
 * Static Port. One binding of a block: the device a port reads or writes, and the type the block's file gives that
 * port. A blackboard takes a port between brackets and gives the device's value:
 *
 *   const bool active = b[Active];
 *   b[Command] = 0.0f;
 *
 * An input's port is to a const value, static_port_t<const float, "nav.z">, so what the blackboard gives for it can
 * be read and not written. The blackboard refuses a port whose device it doesn't hold as the port's type.
 *
 * A block is a class template over four structs, which a node fills in for each instance of the block:
 *
 *   params_t  a constant for each of the block's params
 *   input_t   a port for each device it reads, or a static_constant_t for an input the instance gives a value
 *   output_t  a port for each device it writes
 *   state_t   a port for each device that holds its state between cycles
 *
 * A block names what it takes from the four as tokens, each with the type its file gives, and uses those:
 *
 *   static constexpr auto Limit = static_param<float>(T_Params::Limit);
 *   static constexpr auto Active = static_input<bool>(T_Input::Active);
 *   static constexpr auto Command = static_output<float>(T_Output::Command);
 *   static constexpr auto Integral = static_state<float>(T_State::Integral);
 *
 * A token is the port it is made from. Making it checks the port: its type, and that an input is one the block can
 * only read and an output or a state one it can write.
 *
 * A block of a vehicle doesn't write its tokens out. tools/vehicle2cpp.py writes them from the block's file, the one
 * place that says what the block takes, and the block's header includes them inside its class.
 */
template <typename T, static_name_t Name>
struct static_port_t
{
	using T_Value = T;

	static constexpr auto name = Name;
};

/*
 * Static Element. One element of an array port, chosen as the program runs.
 */
template <typename T, static_name_t... Names>
struct static_element_t
{
	using T_Value = T;

	size_t index;
};

/*
 * Static Ports. An array port of a block: the device each element is bound to, in order, each of the type the
 * block's file gives the array's elements. An index between brackets gives one element's port:
 *
 *   b[T_Output::engine_thrust[i]] = 0.0f;
 *
 * When the devices are the values of one array on the blackboard, each the next, that is the array indexed.
 */
template <typename T, static_name_t... Names>
struct static_ports_t
{
	using T_Value = T;

	static constexpr size_t count = sizeof...(Names);

	constexpr static_element_t<T, Names...> operator[](const size_t index) const
	{
		return { index };
	}
};

/*
 * Static Constant. An input of a block bound to a value and not a device: it reads as that value, always.
 */
template <typename T>
struct static_constant_t
{
	using T_Value = T;

	T value;
};

//The struct of a block with no params, no inputs, no outputs or no state.
struct static_none_t
{
};

//The type a port gives its device.
template <auto Port>
using port_type_t = std::remove_const_t<typename decltype(Port)::T_Value>;

template <typename T_Port>
constexpr bool is_static_port = false;

template <typename T, static_name_t Name>
constexpr bool is_static_port<static_port_t<T, Name>> = true;

template <typename T>
constexpr bool is_static_port<static_constant_t<T>> = true;

template <typename T_Ports>
constexpr bool is_static_ports = false;

template <typename T, static_name_t... Names>
constexpr bool is_static_ports<static_ports_t<T, Names...>> = true;

//Whether a port is one a block can only read: a port to a const value, or a constant.
template <typename T_Port>
constexpr bool is_static_read_only = false;

template <typename T, static_name_t Name>
constexpr bool is_static_read_only<static_port_t<const T, Name>> = true;

template <typename T, static_name_t... Names>
constexpr bool is_static_read_only<static_ports_t<const T, Names...>> = true;

template <typename T>
constexpr bool is_static_read_only<static_constant_t<T>> = true;

//A block's param: the value, which must be a T.
template <typename T, typename T_Value>
constexpr T static_param(const T_Value value)
{
	static_assert(std::is_same_v<T, T_Value>, "a block's param is given a value of another type");
	return value;
}

//A block's token for an input: the port, which must be to a T the block can only read.
template <typename T, typename T_Port>
constexpr T_Port static_input(const T_Port port)
{
	static_assert(is_static_port<T_Port>, "a block's input isn't bound to one device or one value");
	static_assert(std::is_same_v<T, std::remove_const_t<typename T_Port::T_Value>>, "a block's input is bound to a port of another type");
	static_assert(is_static_read_only<T_Port>, "a block's input is bound to a port it could write");
	return port;
}

//A block's token for an output: the port, which must be to a T the block can write.
template <typename T, typename T_Port>
constexpr T_Port static_output(const T_Port port)
{
	static_assert(is_static_port<T_Port>, "a block's output isn't bound to one device");
	static_assert(std::is_same_v<T, std::remove_const_t<typename T_Port::T_Value>>, "a block's output is bound to a port of another type");
	static_assert(!is_static_read_only<T_Port>, "a block's output is bound to a port it can only read");
	return port;
}

//A block's token for a state, which it writes as it does an output.
template <typename T, typename T_Port>
constexpr T_Port static_state(const T_Port port)
{
	static_assert(is_static_port<T_Port>, "a block's state isn't bound to one device");
	static_assert(std::is_same_v<T, std::remove_const_t<typename T_Port::T_Value>>, "a block's state is bound to a port of another type");
	static_assert(!is_static_read_only<T_Port>, "a block's state is bound to a port it can only read");
	return port;
}

//A block's token for an input that is an array of N, or of however many the instance binds when N is left out.
template <typename T, size_t N = 0, typename T_Ports = void>
constexpr T_Ports static_inputs(const T_Ports ports)
{
	static_assert(is_static_ports<T_Ports>, "a block's array input isn't bound to an array port");
	static_assert(std::is_same_v<T, std::remove_const_t<typename T_Ports::T_Value>>, "a block's array input is bound to a port of another type");
	static_assert(N == 0 || T_Ports::count == N, "a block's array input is bound to an array of another length");
	static_assert(is_static_read_only<T_Ports>, "a block's array input is bound to a port it could write");
	return ports;
}

//A block's token for an output that is an array of N.
template <typename T, size_t N, typename T_Ports>
constexpr T_Ports static_outputs(const T_Ports ports)
{
	static_assert(is_static_ports<T_Ports>, "a block's array output isn't bound to an array port");
	static_assert(std::is_same_v<T, std::remove_const_t<typename T_Ports::T_Value>>, "a block's array output is bound to a port of another type");
	static_assert(T_Ports::count == N, "a block's array output is bound to an array of another length");
	static_assert(!is_static_read_only<T_Ports>, "a block's array output is bound to a port it can only read");
	return ports;
}

//A block's token for a state that is an array of N.
template <typename T, size_t N, typename T_Ports>
constexpr T_Ports static_states(const T_Ports ports)
{
	static_assert(is_static_ports<T_Ports>, "a block's array state isn't bound to an array port");
	static_assert(std::is_same_v<T, std::remove_const_t<typename T_Ports::T_Value>>, "a block's array state is bound to a port of another type");
	static_assert(T_Ports::count == N, "a block's array state is bound to an array of another length");
	static_assert(!is_static_read_only<T_Ports>, "a block's array state is bound to a port it can only read");
	return ports;
}
