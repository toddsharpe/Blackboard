#pragma once

#include "src_falcon/boards/Afts.h"
#include "src_falcon/boards/BoostMech.h"
#include "src_falcon/boards/Engine.h"
#include "src_falcon/boards/Fin.h"
#include "src_falcon/boards/Gnc.h"
#include "src_falcon/boards/Pad.h"
#include "src_falcon/boards/SimLink.h"
#include "src_falcon/boards/UpperMech.h"

/*
 * The sim node's board, the other end of every other board: it reads what each board drove, and writes what each
 * senses.
 */
namespace SimBoard
{
	inline constexpr int engines = 10;
	inline constexpr int fins = 2;
	inline constexpr int stages = 2;

	struct inputs_t
	{
		EngineBoard::outputs_t engine[engines];
		FinBoard::outputs_t fin[fins];
		GncBoard::outputs_t gnc[stages];
		BoostMechBoard::outputs_t boost_mech;
		UpperMechBoard::outputs_t upper_mech;
		AftsBoard::outputs_t afts[stages];
		PadBoard::outputs_t pad;
	};

	struct outputs_t
	{
		EngineBoard::inputs_t engine[engines];
		FinBoard::inputs_t fin[fins];
		GncBoard::inputs_t gnc[stages];
		BoostMechBoard::inputs_t boost_mech;
		UpperMechBoard::inputs_t upper_mech;
		AftsBoard::inputs_t afts[stages];
		PadBoard::inputs_t pad;
	};

	inline constexpr int boards = engines + fins + stages + 1 + 1 + stages + 1;

	//What every board last drove, and where each board's datagrams come from.
	inline int fd = -1;
	inline inputs_t driven = {};
	inline sockaddr_in addresses[boards] = {};
	inline bool known[boards] = {};

	//Calls visit for each board: its place, its node's name, what it drives and what it senses.
	template <typename T_Visit>
	void each(inputs_t& in, const outputs_t& out, T_Visit&& visit)
	{
		static constexpr const char* engine_names[engines] = { "m1", "m2", "m3", "m4", "m5", "m6", "m7", "m8", "m9", "mvac" };
		static constexpr const char* fin_names[fins] = { "fin1", "fin2" };
		static constexpr const char* gnc_names[stages] = { "s1_gnc", "s2_gnc" };
		static constexpr const char* afts_names[stages] = { "s1_afts", "s2_afts" };

		int board = 0;
		for (int i = 0; i < engines; i++)
			visit(board++, engine_names[i], in.engine[i], out.engine[i]);
		for (int i = 0; i < fins; i++)
			visit(board++, fin_names[i], in.fin[i], out.fin[i]);
		for (int i = 0; i < stages; i++)
			visit(board++, gnc_names[i], in.gnc[i], out.gnc[i]);
		visit(board++, "s1_mech", in.boost_mech, out.boost_mech);
		visit(board++, "s2_mech", in.upper_mech, out.upper_mech);
		for (int i = 0; i < stages; i++)
			visit(board++, afts_names[i], in.afts[i], out.afts[i]);
		visit(board++, "pad1", in.pad, out.pad);
	}

	inline bool open()
	{
		if (fd >= 0)
			return true;

		fd = socket(AF_INET, SOCK_DGRAM | SOCK_NONBLOCK, 0);
		if (fd < 0)
			return false;

		sockaddr_in local = {};
		local.sin_family = AF_INET;
		local.sin_port = htons(SimLink::port);
		local.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
		if (bind(fd, reinterpret_cast<const sockaddr*>(&local), sizeof(local)) != 0)
		{
			close(fd);
			fd = -1;
		}

		return fd >= 0;
	}

	//Takes every datagram waiting, each from the board whose name and size it has.
	inline bool read(inputs_t& in)
	{
		if (!open())
			return false;

		static const outputs_t none = {};
		uint8_t frame[SimLink::max_size];
		while (true)
		{
			sockaddr_in from = {};
			socklen_t size = sizeof(from);
			const ssize_t length = recvfrom(fd, frame, sizeof(frame), 0, reinterpret_cast<sockaddr*>(&from), &size);
			if (length < 0)
				break;

			each(driven, none, [&](const int board, const char* const name, auto& drive, const auto&)
			{
				if (length != static_cast<ssize_t>(SimLink::name_size + sizeof(drive)) || strncmp(reinterpret_cast<const char*>(frame), name, SimLink::name_size) != 0)
					return;

				memcpy(&drive, &frame[SimLink::name_size], sizeof(drive));
				addresses[board] = from;
				known[board] = true;
			});
		}

		in = driven;
		return true;
	}

	//Sends each board it has heard from what that board senses.
	inline bool write(const outputs_t& out)
	{
		if (!open())
			return false;

		each(driven, out, [&](const int board, const char*, auto&, const auto& sense)
		{
			if (known[board])
				sendto(fd, &sense, sizeof(sense), 0, reinterpret_cast<const sockaddr*>(&addresses[board]), sizeof(addresses[board]));
		});
		return true;
	}
}
