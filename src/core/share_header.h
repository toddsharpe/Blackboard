#pragma once

#include "core/pack.h"
#include "core/time.h"
#include <cstddef>
#include <cstdint>
#include <cstring>

/*
 * A share's frame, the one Control's nodes send. All integers little endian.
 *
 *   0   u8        the frame's type, 0
 *   1   7 bytes   the sending node's name, zero padded
 *   8   i64       the sender's cycle time
 *   16  u16       which fragment of the schema this frame carries
 *   18  u16       how many fragments the schema has
 *   20  16 bytes  the MD5 of the schema's text
 *   36  16 bytes  one fragment of the schema's text, deflated
 *   52            the devices' values, end to end
 *
 * The schema names and types every device, so a listener that catches every fragment can read the frame knowing
 * nothing else. Each frame carries the next fragment in turn.
 */

//What identifies a share's frames: its sender and its schema.
struct share_spec_t
{
	static constexpr size_t node_size = 7;
	static constexpr size_t hash_size = 16;
	static constexpr size_t fragment_size = 16;

	char node[node_size + 1];
	uint8_t hash[hash_size];
	const uint8_t* schema;
	uint16_t fragments;
};

struct share_header_t
{
	static constexpr size_t size = 52;
	static constexpr uint8_t type = 0;

	//Sequence is the frame's place in its share's run, which picks the schema fragment it carries.
	static size_t pack(uint8_t* const buffer, const share_spec_t& spec, const nano_t time, const uint64_t sequence)
	{
		const uint16_t index = spec.fragments != 0 ? static_cast<uint16_t>(sequence % spec.fragments) : 0;
		memset(buffer, 0, size);
		buffer[0] = type;
		memcpy(buffer + 1, spec.node, share_spec_t::node_size);
		pack_le(buffer + 8, time);
		pack_le(buffer + 16, index);
		pack_le(buffer + 18, spec.fragments);
		memcpy(buffer + 20, spec.hash, share_spec_t::hash_size);
		if (spec.schema != nullptr)
			memcpy(buffer + 36, spec.schema + index * share_spec_t::fragment_size, share_spec_t::fragment_size);

		return size;
	}

	//Whether the frame is one of this share's: its type, its sender and its schema's hash.
	static bool matches(const uint8_t* const buffer, const share_spec_t& spec)
	{
		return buffer[0] == type
			&& memcmp(buffer + 1, spec.node, share_spec_t::node_size) == 0
			&& memcmp(buffer + 20, spec.hash, share_spec_t::hash_size) == 0;
	}

	//The sender's cycle time in the frame.
	static nano_t stamp(const uint8_t* const buffer)
	{
		nano_t time = 0;
		unpack_le(buffer + 8, time);
		return time;
	}
};
