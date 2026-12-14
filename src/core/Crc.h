#pragma once

#include <cstdint>
#include <cstddef>

//Constants from https://crccalc.com/
namespace Crc
{
	struct config16_t
	{
		uint16_t check;
		uint16_t poly;
		uint16_t init;
		bool ref_in;
		bool ref_out;
		uint16_t xor_out;
	};

	static constexpr config16_t SDLC
	{
		.check = 0x906E,
		.poly = 0x1021,
		.init = 0xFFFF,
		.ref_in = true,
		.ref_out = true,
		.xor_out = 0xFFFF
	};

	struct config8_t
	{
		uint8_t check;
		uint8_t poly;
		uint8_t init;
		//bool ref_in;
		//bool ref_out;
		//uint8_t xor_out;
	};

	static constexpr config8_t NRSC_5
	{
		.check = 0xF7,
		.poly = 0x31,
		.init = 0xFF,
		//.ref_in = false,
		//.ref_out = false,
		//.xor_out = 0
	};

	uint16_t calculate(const void *const data, const size_t length, const config16_t& config, const uint16_t partial_crc = 0);

	uint8_t calc8(const void* const data, const size_t length, const config8_t& config);

	uint32_t calc32(const void* const data, const size_t length);

	//CRC-32/ISO-HDLC, usable at compile time.
	constexpr uint32_t calc32(const char* const c_str)
	{
		uint32_t crc = 0xFFFFFFFF;
		for (size_t i = 0; c_str[i] != '\0'; i++)
		{
			crc = crc ^ static_cast<uint8_t>(c_str[i]);
			for (int j = 7; j >= 0; j--)
			{
				const uint32_t mask = -(crc & 1);
				crc = (crc >> 1) ^ (0xEDB88320 & mask);
			}
		}
		return ~crc;
	}
}
