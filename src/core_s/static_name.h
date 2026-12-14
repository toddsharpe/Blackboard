#pragma once

#include <cstddef>

/*
 * Static Name. Lets a string literal be a template argument.
 */
template <size_t N>
struct static_name_t
{
	constexpr static_name_t(const char (&name)[N]) :
		value()
	{
		for (size_t i = 0; i < N; i++)
			value[i] = name[i];
	}

	constexpr bool is_match(const char* const name) const
	{
		for (size_t i = 0; i < N; i++)
		{
			if (value[i] != name[i])
				return false;
		}

		return true;
	}

	char value[N];
};
