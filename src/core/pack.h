#pragma once

#include <bit>
#include <cstddef>
#include <cstdint>
#include <type_traits>

/*
 * Packs a value into a buffer in little endian, whatever the host's byte order. Returns the bytes written.
 */
template <typename T>
size_t pack_le(uint8_t* const buffer, const T value)
{
	static_assert(sizeof(T) <= sizeof(uint64_t));

	uint64_t bits = 0;
	if constexpr (std::is_same_v<T, float>)
		bits = std::bit_cast<uint32_t>(value);
	else if constexpr (std::is_same_v<T, double>)
		bits = std::bit_cast<uint64_t>(value);
	else
		bits = static_cast<uint64_t>(value);

	for (size_t i = 0; i < sizeof(T); i++)
		buffer[i] = static_cast<uint8_t>(bits >> (8 * i));

	return sizeof(T);
}

/*
 * Unpacks a value packed by pack_le. Returns the bytes read.
 */
template <typename T>
size_t unpack_le(const uint8_t* const buffer, T& value)
{
	static_assert(sizeof(T) <= sizeof(uint64_t));

	uint64_t bits = 0;
	for (size_t i = 0; i < sizeof(T); i++)
		bits |= static_cast<uint64_t>(buffer[i]) << (8 * i);

	if constexpr (std::is_same_v<T, float>)
		value = std::bit_cast<float>(static_cast<uint32_t>(bits));
	else if constexpr (std::is_same_v<T, double>)
		value = std::bit_cast<double>(bits);
	else if constexpr (std::is_same_v<T, bool>)
		value = bits != 0;
	else
		value = static_cast<T>(bits);

	return sizeof(T);
}
