#pragma once
#pragma once

#include "core/assert.h"
#include "core/blackboard_id.h"
#include "core/type_codes.h"
#include <functional>
#include <unordered_map>
#include <cstring>
#include <algorithm>

//TODO(tsharpe): Current implementation allows for adding two keys with same name different types.

class BlackboardBuilder;
class Blackboard;

/*
 * Token.
 */
struct token_t
{
public:
	friend BlackboardBuilder;
	friend Blackboard;

	constexpr token_t() :
		id()
	{

	}

	bool is_valid() const
	{
		return id != 0;
	}

	bool is_match(const BlackboardID id) const
	{
		return this->id == id;
	}

private:
	BlackboardID id;
};

struct input_token_t : public token_t
{
public:
	constexpr input_token_t(const TypeCode type) :
		token_t(),
		type(type)
	{

	}
	const TypeCode type;
};

struct output_token_t : public token_t
{
public:
	constexpr output_token_t(const TypeCode type) :
		token_t(),
		type(type)
	{

	}

	const TypeCode type;
};

struct state_token_t : public token_t
{
public:
	constexpr state_token_t(const TypeCode type) :
		token_t(),
		type(type)
	{

	}
	const TypeCode type;
};

template <typename T>
constexpr auto blackboard_type()
{
	if constexpr (std::is_enum_v<T>)
	{
		return std::underlying_type_t<T>{};
	}
	else
	{
		return T{};
	}
}

template <typename T>
class Input : public token_t
{
public:
	using T_Value = T;
	using T_blackboard = std::conditional_t<std::is_enum_v<T>, std::underlying_type<T>, std::type_identity<T>>::type;

	constexpr Input() :
		token_t()
	{

	}
	static constexpr bool can_read = true;
	static constexpr bool can_write = false;
};

template <typename T>
class Output : public token_t
{
public:
	using T_Value = T;
	using T_blackboard = std::conditional_t<std::is_enum_v<T>, std::underlying_type<T>, std::type_identity<T>>::type;

	constexpr Output() :
		token_t()
	{

	}
	static constexpr bool can_read = false;
	static constexpr bool can_write = true;
};

template <typename T>
class State : public token_t
{
public:
	using T_Value = T;
	using T_blackboard = std::conditional_t<std::is_enum_v<T>, std::underlying_type<T>, std::type_identity<T>>::type;

	constexpr State() :
		token_t()
	{

	}
	static constexpr bool can_read = true;
	static constexpr bool can_write = true;
};

/*
 * Value.
 */
template <typename T>
class Value
{
public:
	using ChangedCallback = std::function<bool(const T&, const T&)>;

	constexpr Value() :
		value(),
		callback()
	{

	}

	constexpr Value(const T& init) :
		value(init),
		callback()
	{

	}

	constexpr Value(const T& init, const ChangedCallback& callback) :
		value(init),
		callback(callback)
	{

	}

	const T& get() const
	{
		return value;
	}

	void set(const T& value)
	{
		const bool allowed = callback ? callback(this->value, value) : true;
		if (allowed)
			this->value = value;
	}

	T& ref()
	{
		return value;
	}

private:
	T value;
	ChangedCallback callback;
};

/*
 * Blackboard Table.
 */
template <typename T>
class BlackboardTable
{
public:
	constexpr BlackboardTable() :
		elements()
	{

	}

	bool add(const BlackboardID id, const T& init = T())
	{
		return elements.emplace(id, Value<T>(init)).second;
	}

	bool add(const BlackboardID id, const typename Value<T>::ChangedCallback& callback, const T& init = T())
	{
		return elements.emplace(id, Value<T>(init, callback)).second;
	}

	bool contains(const BlackboardID id) const
	{
		return elements.count(id) != 0;
	}

	void set(const BlackboardID id, const T& value)
	{
		elements.at(id).set(value);
	}

	const T& get(const BlackboardID id) const
	{
		return elements.at(id).get();
	}

	T& ref(const BlackboardID id)
	{
		return elements.at(id).ref();
	}

	size_t count() const
	{
		return elements.size();
	}

private:
	std::unordered_map<BlackboardID, Value<T>> elements;
};

/*
 * Blackboard Tables.
 */
template <typename... Types>
class BlackboardTables
{
public:
	constexpr BlackboardTables() : elements()
	{

	}

	template <typename T>
	bool add(const BlackboardID id, const T& init = T())
	{
		return get<T>().add(id, init);
	}

	template <typename T>
	bool add(const BlackboardID id, const typename Value<T>::ChangedCallback& callback, const T& init = T())
	{
		return get<T>().add(id, callback, init);
	}

	template <typename T>
	bool contains(const BlackboardID id) const
	{
		return get<T>().contains(id);
	}

	template <typename T>
	void set(const BlackboardID id, const T& value)
	{
		get<T>().set(id, value);
	}

	template <typename T>
	const T& get(const BlackboardID id) const
	{
		return get<T>().get(id);
	}

	template <typename T>
	T& value(const BlackboardID id)
	{
		return get<T>().ref(id);
	}

private:
	std::tuple<BlackboardTable<Types>...> elements;

	template <unsigned int Index>
	using getTypeOfElement = typename std::tuple_element<Index, decltype(elements)>::type;

	template<typename T, unsigned int Index>
	using isRightElement = std::is_same<getTypeOfElement<Index>, T>;

	template<typename T, unsigned int Index = 0>
	struct find_element_t : public std::conditional_t<
		isRightElement<T, Index>::value,
		std::integral_constant<decltype(Index), Index>,
		find_element_t<T, Index + 1>>
	{};

	template <typename T>
	BlackboardTable<T>& get()
	{
		constexpr unsigned int index = find_element_t<BlackboardTable<T>>::value;
		return std::get<index>(elements);
	}

	template <typename T>
	const BlackboardTable<T>& get() const
	{
		return const_cast<BlackboardTables*>(this)->get<T>();
	}
};

/*
 * Blackboard Store.
 */
using BlackboardStore = BlackboardTables<
	bool,
	uint8_t, uint16_t, uint32_t, uint64_t,
	int8_t, int16_t, int32_t, int64_t,
	float, double>;

/*
 * Blackboard.
 */
class Blackboard
{
public:
	constexpr Blackboard() :
		values()
	{

	}

	constexpr Blackboard(BlackboardStore* values) :
		values(values)
	{

	}

	template <typename T>
	typename T::T_Value get(const T& token) const
	{
		static_assert(T::can_read);

		if (!token.is_valid())
		{
			DebugAssert(false);
			return typename T::T_Value{};
		}
		const typename T::T_blackboard value = values->get<typename T::T_blackboard>(token.id);
		return static_cast<typename T::T_Value>(value);
	}

	template <typename T_Value>
	T_Value get(const input_token_t& token) const
	{
		if (!token.is_valid())
		{
			DebugAssert(false);
			return T_Value{};
		}
		return values->get<T_Value>(token.id);
	}

	template <typename T_Value>
	T_Value get(const state_token_t& token) const
	{
		if (!token.is_valid())
		{
			DebugAssert(false);
			return T_Value{};
		}
		return values->get<T_Value>(token.id);
	}

	template <typename T>
	typename T::T_Value operator[](const T& token) const
	{
		static_assert(T::can_read);

		if (!token.is_valid())
		{
			DebugAssert(false);
			return typename T::T_Value{};
		}
		return values->get<typename T::T_blackboard>(token.id);
	}

	template <typename T>
	void set(const T& token, const typename T::T_Value value) const
	{
		static_assert(T::can_write);

		if (!token.is_valid())
		{
			DebugAssert(false);
			return;
		}
		return values->set<typename T::T_blackboard>(token.id, static_cast<typename T::T_blackboard>(value));
	}

	template <typename T_Value>
	void set(const output_token_t& token, const T_Value value) const
	{
		if (!token.is_valid())
		{
			DebugAssert(false);
			return;
		}
		using T_blackboard = std::conditional_t<std::is_enum_v<T_Value>, std::underlying_type<T_Value>, std::type_identity<T_Value>>::type;
		return values->set<T_blackboard>(token.id, value);
	}

	template <typename T_Value>
	void set(const state_token_t& token, const T_Value value) const
	{
		if (!token.is_valid())
		{
			DebugAssert(false);
			return;
		}
		using T_blackboard = std::conditional_t<std::is_enum_v<T_Value>, std::underlying_type<T_Value>, std::type_identity<T_Value>>::type;
		return values->set<T_blackboard>(token.id, value);
	}

	template <typename T_Value>
	bool set(const BlackboardID id, const T_Value value) const
	{
		if (values == nullptr)
		{
			DebugAssert(false);
			return false;
		}

		if (!values->contains<T_Value>(id))
			return false;

		values->set<T_Value>(id, value);
		return true;
	}

	template <typename T>
	typename T::T_Value& operator[](const T& token)
	{
		if (!token.is_valid())
		{
			DebugAssert(false);
			static typename T::T_Value invalid;
			invalid = typename T::T_Value{};
			return invalid;
		}
		typename T::T_blackboard& value = values->value<typename T::T_blackboard>(token.id);
		return reinterpret_cast<typename T::T_Value&>(value);
	}

private:
	BlackboardStore* values;
};

/*
 * Blackboard Builder.
 */
class BlackboardBuilder
{
public:
	enum class Op
	{
		add,
		get
	};
	typedef void (*Operation)(const Op op, const char*, const TypeCode);
	BlackboardBuilder(BlackboardStore& values, const Operation on_operation = nullptr) :
		values(values),
		on_operation(on_operation),
		path()
	{

	}
	
	template <size_t N>
	BlackboardBuilder(BlackboardStore& values, const char (&path)[N], const Operation on_operation = nullptr) :
		values(values),
		on_operation(on_operation),
		path()
	{
		const size_t copy = std::clamp<size_t>(N, 0, max_path);
		memcpy(this->path, path, copy);
		this->path[max_path] = '\0';
	}

	BlackboardBuilder root() const
	{
		return BlackboardBuilder(values, on_operation);
	}

	BlackboardBuilder sub_builder(const char *name) const
	{
		char full[max_path + 1] = {};
		const int ret = strlen(path)
			? snprintf(full, sizeof(full), "%s.%s", path, name)
			: snprintf(full, sizeof(full), "%s", name);
		full[ret] = '\0';
		
		return BlackboardBuilder(values, full, on_operation);
	}

	Blackboard blackboard() const
	{
		return Blackboard(&values);
	}

	template <typename T>
	bool add(const char* name, T& token, typename T::T_Value init = typename T::T_Value()) const
	{
		static_assert(T::can_write);

		if (token.is_valid())
			return false;

		char full[max_path + 1] = {};
		const int ret = strlen(path)
			? snprintf(full, sizeof(full), "%s.%s", path, name)
			: snprintf(full, sizeof(full), "%s", name);
		if (static_cast<size_t>(ret) >= max_path)
			return false;
		full[ret] = '\0';

		if (on_operation)
			on_operation(Op::add, full, get_type_code<typename T::T_blackboard>());

		const BlackboardID id = blackboard_id(full);
		if (!values.add<typename T::T_blackboard>(id, static_cast<typename T::T_blackboard>(init)))
			return false;

		token.id = id;
		return true;
	}

	bool add(const char* name, output_token_t& token) const
	{
		if (token.is_valid())
			return false;
		
		switch (token.type)
		{
			case TypeCode::bool_:
				return add<bool>(name, token);
			
			case TypeCode::u8:
				return add<uint8_t>(name, token);
			case TypeCode::u16:
				return add<uint16_t>(name, token);
			case TypeCode::u32:
				return add<uint32_t>(name, token);
			case TypeCode::u64:
				return add<uint64_t>(name, token);

			case TypeCode::i8:
				return add<int8_t>(name, token);
			case TypeCode::i16:
				return add<int16_t>(name, token);
			case TypeCode::i32:
				return add<int32_t>(name, token);
			case TypeCode::i64:
				return add<int64_t>(name, token);

			case TypeCode::f32:
				return add<float>(name, token);
			case TypeCode::f64:
				return add<double>(name, token);

			default:
				DebugAssert(false);
				return false;
		}
	}

	template <typename T>
	bool add(const char* name, output_token_t& token) const
	{
		Output<T> wrapped;
		if (!add(name, wrapped))
			return false;

		token.id = wrapped.id;
		return true;
	}

	template <typename T>
	bool get(const char* name, T& token) const
	{
		static_assert(T::can_read);

		char full[max_path + 1] = {};
		const int ret = strlen(path)
			? snprintf(full, sizeof(full), "%s.%s", path, name)
			: snprintf(full, sizeof(full), "%s", name);
		if (static_cast<size_t>(ret) >= max_path)
			return false;
		full[ret] = '\0';

		if (on_operation)
			on_operation(Op::get, full, get_type_code<typename T::T_blackboard>());

		const BlackboardID id = blackboard_id(full);
		if (!values.contains<typename T::T_blackboard>(id))
			return false;

		token.id = id;
		return true;
	}

	bool get(const char* name, input_token_t& token) const
	{
		switch (token.type)
		{
			case TypeCode::bool_:
				return get<bool>(name, token);
			
			case TypeCode::u8:
				return get<uint8_t>(name, token);
			case TypeCode::u16:
				return get<uint16_t>(name, token);
			case TypeCode::u32:
				return get<uint32_t>(name, token);
			case TypeCode::u64:
				return get<uint64_t>(name, token);

			case TypeCode::i8:
				return get<int8_t>(name, token);
			case TypeCode::i16:
				return get<int16_t>(name, token);
			case TypeCode::i32:
				return get<int32_t>(name, token);
			case TypeCode::i64:
				return get<int64_t>(name, token);

			case TypeCode::f32:
				return get<float>(name, token);
			case TypeCode::f64:
				return get<double>(name, token);

			default:
				DebugAssert(false);
				return false;
		}
	}

	template <typename T>
	bool get(const char* name, input_token_t& token) const
	{
		Input<T> wrapped;
		if (!get(name, wrapped))
			return false;

		token.id = wrapped.id;
		return true;
	}

private:
	static constexpr size_t max_path = 64;

	BlackboardStore& values;
	Operation on_operation;
	char path[max_path + 1];
};
