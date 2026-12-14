#pragma once

#include <type_traits>
#include <cstdint>
#include <cstring>

enum class TypeCode : uint8_t
{
	bool_,
	u8,
	u16,
	u32,
	u64,
	i8,
	i16,
	i32,
	i64,
	f32,
	f64
};

const char type_code_names[][5] = 
{
	"bool",
	"u8",
	"u16",
	"u32",
	"u64",
	"i8",
	"i16",
	"i32",
	"i64",
	"f32",
	"f64"
};

template <typename T>
constexpr TypeCode get_type_code()
{
	if constexpr (std::is_same<bool, T>::value)
		return TypeCode::bool_;
	else if constexpr (std::is_same<uint8_t, T>::value)
		return TypeCode::u8;
	else if constexpr (std::is_same<uint16_t, T>::value)
		return TypeCode::u16;
	else if constexpr (std::is_same<uint32_t, T>::value)
		return TypeCode::u32;
	else if constexpr (std::is_same<uint64_t, T>::value)
		return TypeCode::u64;

	else if constexpr (std::is_same<int8_t, T>::value)
		return TypeCode::i8;
	else if constexpr (std::is_same<int16_t, T>::value)
		return TypeCode::i16;
	else if constexpr (std::is_same<int32_t, T>::value)
		return TypeCode::i32;
	else if constexpr (std::is_same<int64_t, T>::value)
		return TypeCode::i64;

	else if constexpr (std::is_same<float, T>::value)
		return TypeCode::f32;
	else if constexpr (std::is_same<double, T>::value)
		return TypeCode::f64;

	else
	{
		static_assert(false, "Not implemented ");
		return static_cast<TypeCode>(0);
	}
}

template <typename T>
inline const char* get_type_name()
{
	constexpr TypeCode type_code = get_type_code<T>();
	return type_code_names[static_cast<int>(type_code)];
}

//Size of a value of this type, in bytes.
inline size_t get_type_size(const TypeCode type_code)
{
	switch (type_code)
	{
		case TypeCode::bool_:
		case TypeCode::u8:
		case TypeCode::i8:
			return 1;

		case TypeCode::u16:
		case TypeCode::i16:
			return 2;

		case TypeCode::u32:
		case TypeCode::i32:
		case TypeCode::f32:
			return 4;

		case TypeCode::u64:
		case TypeCode::i64:
		case TypeCode::f64:
			return 8;
	}

	return 0;
}

inline bool find_type_code(const char* name, TypeCode& type_code)
{
	const size_t count = sizeof(type_code_names) / sizeof(type_code_names[0]);
	for (size_t i = 0; i < count; i++)
	{
		if (strcmp(type_code_names[i], name) == 0)
		{
			type_code = static_cast<TypeCode>(i);
			return true;
		}
	}

	return false;
}
