#pragma once

#include "core_s/StaticBlackboard.h"
#include "core/ShareLink.h"
#include "core/Udp.h"
#include "core/assert.h"
#include "core/pack.h"
#include "core/share_header.h"
#include "core/time.h"

/*
 * Static Schedule. When a frame is due: every Period, Phase into it, on a node whose cycle is Cycle long.
 */
template <nano_t Cycle, nano_t Period, nano_t Phase>
struct static_schedule_t
{
	static_assert(Cycle > 0 && Period > 0 && Period % Cycle == 0, "StaticShareSender: a frame's period isn't a whole number of the node's cycles");
	static_assert(Phase >= 0 && Phase < Period && Phase % Cycle == 0, "StaticShareSender: a frame's phase isn't a cycle within its period");

	static constexpr bool due(const nano_t time)
	{
		return time % Period == Phase;
	}
};

/*
 * Static Gates. The bool devices that must all be true for a frame to go.
 */
template <static_name_t... Names>
struct static_gates_t
{
	template <typename T_Blackboard>
	static bool open(const T_Blackboard& blackboard)
	{
		static_assert((std::is_same_v<decltype(blackboard.template get<Names>()), bool> && ...), "StaticShareSender: a gate isn't a bool");
		return (blackboard.template get<Names>() && ...);
	}
};

/*
 * Static Share Sender.
 *
 * The devices it shares are template arguments, one static_key_t each: the device's name on the blackboard and its
 * type. For a node of a vehicle, tools/gen/share2cpp.py writes the list from the share's file.
 *
 * Each dispatch packs one frame: a share_header_t, then the devices' values in list order, little endian, no padding.
 * Given the share's spec and where it goes at init, it sends the frame there, as a Control node would: to a UDP
 * endpoint, or through the shared memory of a service's name.
 *
 * Only packing the devices is its own. The header and the sending are a ShareLink's, the same code for every share.
 */
template <typename T_Blackboard, typename... Devices>
class StaticShareSender
{
	static_assert(sizeof...(Devices) > 0, "StaticShareSender: no devices");
	static_assert((T_Blackboard::template contains<typename Devices::T_Value>(Devices::id) && ...),
		"StaticShareSender: a device isn't on the blackboard as this type");

public:
	constexpr StaticShareSender() :
		blackboard(),
		link()
	{

	}

	bool init(const T_Blackboard& blackboard)
	{
		this->blackboard = &blackboard;
		return true;
	}

	bool init(const T_Blackboard& blackboard, const Udp::endpoint_t& endpoint, const share_spec_t& spec, const nano_t period)
	{
		this->blackboard = &blackboard;
		return link.init(endpoint, spec, period);
	}

	bool init(const T_Blackboard& blackboard, const char* const service, const share_spec_t& spec, const nano_t period)
	{
		this->blackboard = &blackboard;
		return link.init(service, spec, frame_size, period);
	}

	void dispatch(const nano_t time)
	{
		if (blackboard == nullptr)
		{
			DebugAssert(false);
			return;
		}

		//The link starts the frame with its header, the devices follow, and the link sends it.
		uint8_t buffer[frame_size];
		uint8_t* const frame = link.begin(buffer, time);
		size_t length = share_header_t::size;
		((length += pack<Devices>(frame + length)), ...);
		link.send(frame, length);
	}

private:
	static constexpr size_t size = (sizeof(typename Devices::T_Value) + ...);
	static constexpr size_t frame_size = share_header_t::size + size;

	//Packs the device's value at buffer, returns the bytes written.
	template <typename Device>
	size_t pack(uint8_t* const buffer) const
	{
		const typename Device::T_Value value = static_cast<typename Device::T_Value>(blackboard->template get<Device::name>());
		return pack_le(buffer, value);
	}

	const T_Blackboard* blackboard;
	ShareLink::Sender link;
};
