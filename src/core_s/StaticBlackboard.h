#pragma once

#include "core/assert.h"
#include "core/blackboard_id.h"
#include "core_s/StaticPort.h"
#include "core_s/static_name.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <tuple>
#include <type_traits>

//The type a key's values go by on the wire and by hash: the type itself, an enum by its underlying type.
template <typename T>
using static_plain_t = typename std::conditional_t<std::is_enum_v<T>, std::underlying_type<T>, std::type_identity<T>>::type;

/*
 * Static Key. One blackboard entry: its name, type and initial value.
 */
template <static_name_t Name, typename T, T Init = T{}>
struct static_key_t
{
	using T_Value = T;
	using T_blackboard = static_plain_t<T>;

	static constexpr auto name = Name;
	static constexpr BlackboardID id = blackboard_id(Name.value);
	static constexpr T init = Init;

	//How many devices it is, and the id of each.
	static constexpr bool is_array = false;
	static constexpr size_t size = 1;
	static constexpr std::array<BlackboardID, 1> ids = { id };
};

//The id of an array's element: the hash of its name, which is the array's name and its index in brackets.
constexpr BlackboardID static_element_id(const char* const name, const size_t index)
{
	char text[256] = {};
	size_t length = 0;
	while (name[length] != '\0')
	{
		text[length] = name[length];
		length++;
	}

	char digits[20] = {};
	size_t count = 0;
	size_t rest = index;
	do
	{
		digits[count++] = static_cast<char>('0' + rest % 10);
		rest /= 10;
	} while (rest != 0);

	text[length++] = '[';
	while (count != 0)
		text[length++] = digits[--count];
	text[length++] = ']';
	return blackboard_id(text);
}

template <size_t N>
constexpr std::array<BlackboardID, N> static_element_ids(const char* const name)
{
	std::array<BlackboardID, N> ids = {};
	for (size_t i = 0; i < N; i++)
		ids[i] = static_element_id(name, i);
	return ids;
}

/*
 * Static Array. One blackboard entry that is N values of a type, side by side. Each value is a device of its own,
 * named by the array's name and its index, "engine.thrust[3]", and read, written, shared and commanded by that name
 * as any other device is. A block that takes the whole array indexes it.
 */
template <static_name_t Name, typename T, size_t N>
struct static_array_t
{
	static_assert(N > 0, "StaticBlackboard: an array of no values");

	using T_Value = T;
	using T_blackboard = static_plain_t<T>;

	static constexpr auto name = Name;

	static constexpr bool is_array = true;
	static constexpr size_t size = N;
	static constexpr std::array<BlackboardID, N> ids = static_element_ids<N>(Name.value);
};

/*
 * Static Value. The value of one key, or the values of an array.
 */
template <typename Key>
struct static_value_t
{
	typename Key::T_Value value = Key::init;
};

template <static_name_t Name, typename T, size_t N>
struct static_value_t<static_array_t<Name, T, N>>
{
	T value[N] = {};
};

//The first of a key's values: a key's one value, or an array's first.
template <typename T>
constexpr T* static_begin(T& value)
{
	return &value;
}

template <typename T, size_t N>
constexpr T* static_begin(T (&values)[N])
{
	return values;
}

//Whether a name is a key's: the key's own name, or for an array of so many values, that name with an index in
//brackets. Gives which value it names.
constexpr bool static_name_match(const char* const name, const char* const key, const bool is_array, const size_t size, size_t& element)
{
	size_t i = 0;
	while (key[i] != '\0' && name[i] == key[i])
		i++;
	if (key[i] != '\0')
		return false;

	element = 0;
	if (!is_array)
		return name[i] == '\0';

	//An index as it is written, with no zeros in front.
	if (name[i] != '[' || name[i + 1] < '0' || name[i + 1] > '9' || (name[i + 1] == '0' && name[i + 2] != ']'))
		return false;

	i++;
	while (name[i] >= '0' && name[i] <= '9')
	{
		element = element * 10 + static_cast<size_t>(name[i] - '0');
		if (element >= size)
			return false;
		i++;
	}

	return name[i] == ']' && name[i + 1] == '\0';
}

//Whether one of these ids is the id.
constexpr bool static_has(const BlackboardID* const ids, const size_t size, const BlackboardID id)
{
	for (size_t i = 0; i < size; i++)
	{
		if (ids[i] == id)
			return true;
	}

	return false;
}

//Whether no two devices of the keys have the same id. Same name, same id.
template <typename... Keys>
constexpr bool static_keys_unique()
{
	//Every device's id, an array's values each their own.
	constexpr size_t total = (Keys::size + ... + 0);
	BlackboardID ids[total + 1] = {};
	size_t filled = 0;
	const auto add = [&ids, &filled](const BlackboardID* const more, const size_t size)
	{
		for (size_t i = 0; i < size; i++)
			ids[filled++] = more[i];
	};
	(add(Keys::ids.data(), Keys::size), ...);

	//Sorted, two the same stand side by side, so thousands of devices don't cost the compiler each against every other.
	std::sort(ids, ids + total);
	for (size_t i = 1; i < total; i++)
	{
		if (ids[i - 1] == ids[i])
			return false;
	}

	return true;
}

//Stores a value in whichever of a key's values has the id, when the key holds a T, an enum by its underlying type.
//There is one of these for each pair of types, however many keys there are, and it becomes part of its caller: a key
//of another type leaves nothing behind, not even the comparison of its id.
template <typename T_Slot, typename T>
[[gnu::always_inline]] constexpr bool static_store(T_Slot* const slots, const BlackboardID* const ids, const size_t size, const BlackboardID id, const T value)
{
	if constexpr (std::is_same_v<T, static_plain_t<T_Slot>>)
	{
		for (size_t i = 0; i < size; i++)
		{
			if (ids[i] == id)
			{
				slots[i] = static_cast<T_Slot>(value);
				return true;
			}
		}
	}

	return false;
}

//Loads whichever of a key's values has the id, when the key holds a T, an enum by its underlying type.
template <typename T_Slot, typename T>
[[gnu::always_inline]] constexpr bool static_load(const T_Slot* const slots, const BlackboardID* const ids, const size_t size, const BlackboardID id, T& value)
{
	if constexpr (std::is_same_v<T, static_plain_t<T_Slot>>)
	{
		for (size_t i = 0; i < size; i++)
		{
			if (ids[i] == id)
			{
				value = static_cast<T>(slots[i]);
				return true;
			}
		}
	}

	return false;
}

/*
 * Static Blackboard. The keys are the template arguments, so the set of
 * entries is fixed at compile time. Holds one value per key, an array's values side by side, and nothing else.
 *
 * Its type's name is its whole list of keys, and every function made from it carries that name. So it makes as few
 * as it can: one to read and one to write each key by name, one for each port, and one of each for each type by hash.
 * A node should name its blackboard with a struct that derives from this, so that what is built on the blackboard
 * carries the struct's short name.
 */
template <typename... Keys>
class StaticBlackboard
{
	static_assert(static_keys_unique<Keys...>(), "StaticBlackboard: two keys have the same name, or names with the same hash");

private:
	//Where a name is: which key, and which of its values when the key is an array.
	struct slot_t
	{
		size_t key;
		size_t element;
	};

	//The slot of this name, with count for its key if there isn't one.
	template <static_name_t Name>
	static constexpr slot_t find()
	{
		const char* const names[] = { Keys::name.value... };
		const bool arrays[] = { Keys::is_array... };
		const size_t sizes[] = { Keys::size... };
		for (size_t i = 0; i < count; i++)
		{
			size_t element = 0;
			if (static_name_match(Name.value, names[i], arrays[i], sizes[i], element))
				return { i, element };
		}

		return { count, 0 };
	}

	template <static_name_t Name>
	static constexpr slot_t slot_of()
	{
		constexpr slot_t slot = find<Name>();
		static_assert(slot.key < count, "StaticBlackboard: no key with this name");
		return slot.key < count ? slot : slot_t{ 0, 0 };
	}

	template <static_name_t Name>
	using T_Key = std::tuple_element_t<slot_of<Name>().key, std::tuple<Keys...>>;

	//Where a list of names starts, when they are values of one array, each the next.
	struct run_t
	{
		bool found;
		size_t key;
		size_t first;
	};

	template <static_name_t... Names>
	static constexpr run_t run_of()
	{
		const slot_t slots[] = { slot_of<Names>()..., slot_t{ 0, 0 } };
		const bool arrays[] = { Keys::is_array... };
		if (sizeof...(Names) == 0 || !arrays[slots[0].key])
			return { false, 0, 0 };

		for (size_t i = 1; i < sizeof...(Names); i++)
		{
			if (slots[i].key != slots[0].key || slots[i].element != slots[0].element + i)
				return { false, 0, 0 };
		}

		return { true, slots[0].key, slots[0].element };
	}

	template <static_name_t... Names>
	using T_Run = std::tuple_element_t<run_of<Names...>().key, std::tuple<Keys...>>;

public:
	static constexpr size_t count = sizeof...(Keys);

	constexpr StaticBlackboard() :
		values()
	{

	}

	//Whether a device has this id and is a T. Usable at compile time.
	template <typename T>
	static constexpr bool contains(const BlackboardID id)
	{
		return ((std::is_same_v<T, typename Keys::T_blackboard> && static_has(Keys::ids.data(), Keys::size, id)) || ...);
	}

	template <static_name_t Name>
	typename T_Key<Name>::T_Value get() const
	{
		return static_begin(static_cast<const static_value_t<T_Key<Name>>&>(values).value)[slot_of<Name>().element];
	}

	template <static_name_t Name>
	void set(const typename T_Key<Name>::T_Value value)
	{
		static_begin(static_cast<static_value_t<T_Key<Name>>&>(values).value)[slot_of<Name>().element] = value;
	}

	//The value of the device a port is bound to, to read or to write: only to read when the port is to a const value,
	//as an input's is. The device must be the type the port gives it.
	template <typename T, static_name_t Name>
	constexpr T& operator[](const static_port_t<T, Name>)
	{
		static_assert(std::is_same_v<std::remove_const_t<T>, typename T_Key<Name>::T_Value>, "StaticBlackboard: a port is bound to a key of another type");
		return static_begin(static_cast<static_value_t<T_Key<Name>>&>(values).value)[slot_of<Name>().element];
	}

	template <typename T, static_name_t Name>
	constexpr const T& operator[](const static_port_t<T, Name>) const
	{
		static_assert(std::is_same_v<std::remove_const_t<T>, typename T_Key<Name>::T_Value>, "StaticBlackboard: a port is bound to a key of another type");
		return static_begin(static_cast<const static_value_t<T_Key<Name>>&>(values).value)[slot_of<Name>().element];
	}

	//The value of the device one element of an array port is bound to. When the port's devices are the values of one
	//array, each the next, the element's index is the array's. Otherwise it picks among the devices.
	template <typename T, static_name_t... Names>
	constexpr T& operator[](const static_element_t<T, Names...> element)
	{
		static_assert((std::is_same_v<std::remove_const_t<T>, typename T_Key<Names>::T_Value> && ...), "StaticBlackboard: an array port is bound to a key of another type");
		if constexpr (run_of<Names...>().found)
		{
			DebugAssert(element.index < sizeof...(Names));
			return static_cast<static_value_t<T_Run<Names...>>&>(values).value[run_of<Names...>().first + element.index];
		}
		else
		{
			T* value = nullptr;
			size_t at = 0;
			static_cast<void>(((at++ == element.index
				? (value = &static_begin(static_cast<static_value_t<T_Key<Names>>&>(values).value)[slot_of<Names>().element], true)
				: false) || ...));
			DebugAssert(value != nullptr);
			return *value;
		}
	}

	template <typename T, static_name_t... Names>
	constexpr const T& operator[](const static_element_t<T, Names...> element) const
	{
		static_assert((std::is_same_v<std::remove_const_t<T>, typename T_Key<Names>::T_Value> && ...), "StaticBlackboard: an array port is bound to a key of another type");
		if constexpr (run_of<Names...>().found)
		{
			DebugAssert(element.index < sizeof...(Names));
			return static_cast<const static_value_t<T_Run<Names...>>&>(values).value[run_of<Names...>().first + element.index];
		}
		else
		{
			const T* value = nullptr;
			size_t at = 0;
			static_cast<void>(((at++ == element.index
				? (value = &static_begin(static_cast<const static_value_t<T_Key<Names>>&>(values).value)[slot_of<Names>().element], true)
				: false) || ...));
			DebugAssert(value != nullptr);
			return *value;
		}
	}

	//The value of a port bound to a value and not a device.
	template <typename T>
	constexpr T operator[](const static_constant_t<T> constant) const
	{
		return constant.value;
	}

	template <typename T>
	bool get(const BlackboardID id, T& value) const
	{
		return (static_load(static_begin(static_cast<const static_value_t<Keys>&>(values).value), Keys::ids.data(), Keys::size, id, value) || ...);
	}

	template <typename T>
	bool set(const BlackboardID id, const T value)
	{
		return (static_store(static_begin(static_cast<static_value_t<Keys>&>(values).value), Keys::ids.data(), Keys::size, id, value) || ...);
	}

private:
	//Every key's value, each a base of this, so one is reached by its key's type with no function made to reach it.
	struct values_t : static_value_t<Keys>...
	{
	};

	values_t values;
};
