#pragma once

#include "src_stress/boards/Afts.h"
#include "src_stress/boards/BoostMech.h"
#include "src_stress/boards/Engine.h"
#include "src_stress/boards/Fin.h"
#include "src_stress/boards/Gnc.h"
#include "src_stress/boards/Pad.h"
#include "src_stress/boards/SimLink.h"
#include "src_stress/boards/UpperMech.h"

/*
 * The sim node's board, the other end of every other board: it reads what each board drove, and writes what each
 * senses.
 */
namespace SimBoard
{
	//The booster cores, each with nine engines and two boards of fins, and the upper stage with an engine a core.
	inline constexpr int cores = 12;
	inline constexpr int merlins_per_core = 9;
	inline constexpr int merlins = cores * merlins_per_core;
	inline constexpr int engines = merlins + cores;
	inline constexpr int fins = 2 * cores;
	inline constexpr int stages = cores + 1;

	struct inputs_t
	{
		EngineBoard::outputs_t engine[engines];
		FinBoard::outputs_t fin[fins];
		GncBoard::outputs_t gnc[stages];
		BoostMechBoard::outputs_t boost_mech[cores];
		UpperMechBoard::outputs_t upper_mech;
		AftsBoard::outputs_t afts[stages];
		PadBoard::outputs_t pad;
	};

	struct outputs_t
	{
		EngineBoard::inputs_t engine[engines];
		FinBoard::inputs_t fin[fins];
		GncBoard::inputs_t gnc[stages];
		BoostMechBoard::inputs_t boost_mech[cores];
		UpperMechBoard::inputs_t upper_mech;
		AftsBoard::inputs_t afts[stages];
		PadBoard::inputs_t pad;
	};

	inline constexpr int boards = engines + fins + stages + cores + 1 + stages + 1;

	//What every board last drove, and where each board's datagrams come from.
	inline int fd = -1;
	inline inputs_t driven = {};
	inline sockaddr_in addresses[boards] = {};
	inline bool known[boards] = {};

	//Calls visit for each board: its place, its node's name, what it drives and what it senses.
	template <typename T_Visit>
	void each(inputs_t& in, const outputs_t& out, T_Visit&& visit)
	{
		static constexpr const char* engine_names[engines] = { "am1", "am2", "am3", "am4", "am5", "am6", "am7", "am8", "am9", "bm1", "bm2", "bm3", "bm4", "bm5", "bm6", "bm7", "bm8", "bm9", "cm1", "cm2", "cm3", "cm4", "cm5", "cm6", "cm7", "cm8", "cm9", "dm1", "dm2", "dm3", "dm4", "dm5", "dm6", "dm7", "dm8", "dm9", "em1", "em2", "em3", "em4", "em5", "em6", "em7", "em8", "em9", "fm1", "fm2", "fm3", "fm4", "fm5", "fm6", "fm7", "fm8", "fm9", "gm1", "gm2", "gm3", "gm4", "gm5", "gm6", "gm7", "gm8", "gm9", "hm1", "hm2", "hm3", "hm4", "hm5", "hm6", "hm7", "hm8", "hm9", "im1", "im2", "im3", "im4", "im5", "im6", "im7", "im8", "im9", "jm1", "jm2", "jm3", "jm4", "jm5", "jm6", "jm7", "jm8", "jm9", "km1", "km2", "km3", "km4", "km5", "km6", "km7", "km8", "km9", "lm1", "lm2", "lm3", "lm4", "lm5", "lm6", "lm7", "lm8", "lm9", "mvac1", "mvac2", "mvac3", "mvac4", "mvac5", "mvac6", "mvac7", "mvac8", "mvac9", "mvac10", "mvac11", "mvac12" };
		static constexpr const char* fin_names[fins] = { "afin1", "afin2", "bfin1", "bfin2", "cfin1", "cfin2", "dfin1", "dfin2", "efin1", "efin2", "ffin1", "ffin2", "gfin1", "gfin2", "hfin1", "hfin2", "ifin1", "ifin2", "jfin1", "jfin2", "kfin1", "kfin2", "lfin1", "lfin2" };
		static constexpr const char* gnc_names[stages] = { "a_gnc", "b_gnc", "c_gnc", "d_gnc", "e_gnc", "f_gnc", "g_gnc", "h_gnc", "i_gnc", "j_gnc", "k_gnc", "l_gnc", "s2_gnc" };
		static constexpr const char* mech_names[cores] = { "a_mech", "b_mech", "c_mech", "d_mech", "e_mech", "f_mech", "g_mech", "h_mech", "i_mech", "j_mech", "k_mech", "l_mech" };
		static constexpr const char* afts_names[stages] = { "a_afts", "b_afts", "c_afts", "d_afts", "e_afts", "f_afts", "g_afts", "h_afts", "i_afts", "j_afts", "k_afts", "l_afts", "s2_afts" };

		int board = 0;
		for (int i = 0; i < engines; i++)
			visit(board++, engine_names[i], in.engine[i], out.engine[i]);
		for (int i = 0; i < fins; i++)
			visit(board++, fin_names[i], in.fin[i], out.fin[i]);
		for (int i = 0; i < stages; i++)
			visit(board++, gnc_names[i], in.gnc[i], out.gnc[i]);
		for (int i = 0; i < cores; i++)
			visit(board++, mech_names[i], in.boost_mech[i], out.boost_mech[i]);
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
