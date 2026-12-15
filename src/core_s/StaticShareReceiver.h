#pragma once

#include "core_s/StaticBlackboard.h"
#include "core/ShareLink.h"
#include "core/Udp.h"
#include "core/assert.h"
#include "core/pack.h"
#include "core/share_header.h"
#include "core/time.h"

/*
 * Static Receipt. The devices that say how a share is arriving, each a key of the blackboard:
 *
 *   Count      how many cycles a frame was taken in
 *   Time       the receiver's cycle time when it last took one
 *   Stamp      the sender's cycle time in that frame
 *   Connected  true from taking a frame until a period passes with none
 *   Rejected   frames that arrived but weren't this share; leave it out to keep no count
 */
template <static_name_t Count, static_name_t Time, static_name_t Stamp, static_name_t Connected, static_name_t Rejected = "">
struct static_receipt_t
{
	template <typename T_Blackboard>
	static void update(T_Blackboard& blackboard, const nano_t time, const nano_t period, const bool taken, const nano_t stamp, const uint32_t rejected)
	{
		if constexpr (Rejected.value[0] != '\0')
			blackboard.template set<Rejected>(blackboard.template get<Rejected>() + rejected);

		if (taken)
		{
			blackboard.template set<Count>(blackboard.template get<Count>() + 1);
			blackboard.template set<Time>(time);
			blackboard.template set<Stamp>(stamp);
			blackboard.template set<Connected>(true);
		}

		if (time - blackboard.template get<Time>() >= period)
			blackboard.template set<Connected>(false);
	}
};

//For a receiver that keeps no receipt.
struct static_no_receipt_t
{
	template <typename T_Blackboard>
	static void update(T_Blackboard&, const nano_t, const nano_t, const bool, const nano_t, const uint32_t)
	{

	}
};

/*
 * Static Share Receiver.
 *
 * The devices it receives are template arguments, one static_key_t each: the device's name on the blackboard and its
 * type. For a node of a vehicle, tools/gen/share2cpp.py writes the list from the share's file. A static blackboard
 * can't be added to, so the devices must already be on it.
 *
 * Given the share's spec and where it comes from at init, each dispatch takes the frames waiting there, from a
 * StaticShareSender or a Control node, and updates the receipt. From a UDP endpoint it unpacks the ones that are the
 * share's. From the shared memory of a service's name it unpacks the newest, if one was sent since the last.
 *
 * Only unpacking the devices and keeping the receipt are its own. Taking the frames is a ShareLink's, the same code
 * for every share.
 */
template <typename T_Blackboard, typename T_Receipt, typename... Devices>
class StaticShareReceiver
{
	static_assert(sizeof...(Devices) > 0, "StaticShareReceiver: no devices");
	static_assert((T_Blackboard::template contains<typename Devices::T_Value>(Devices::id) && ...),
		"StaticShareReceiver: a device isn't on the blackboard as this type");

public:
	constexpr StaticShareReceiver() :
		blackboard(),
		period(),
		link()
	{

	}

	bool init(T_Blackboard& blackboard)
	{
		this->blackboard = &blackboard;
		return true;
	}

	bool init(T_Blackboard& blackboard, const Udp::endpoint_t& endpoint, const share_spec_t& spec, const nano_t period)
	{
		static_assert(frame_size <= Udp::max_size, "StaticShareReceiver: a frame is more than a datagram carries");
		this->blackboard = &blackboard;
		this->period = period;
		return link.init(endpoint, spec, frame_size);
	}

	bool init(T_Blackboard& blackboard, const char* const service, const share_spec_t& spec, const nano_t period)
	{
		this->blackboard = &blackboard;
		this->period = period;
		return link.init(service, spec, frame_size);
	}

	void dispatch(const nano_t time)
	{
		if (blackboard == nullptr)
		{
			DebugAssert(false);
			return;
		}

		if (!link.is_open())
			return;

		//The newest frame of the share's that was waiting, if any, is the one unpacked.
		uint8_t buffer[ShareLink::Receiver::room(frame_size)];
		const ShareLink::taken_t taken = link.take(buffer);
		if (taken.frame != nullptr)
		{
			size_t offset = share_header_t::size;
			((offset += unpack<Devices>(taken.frame + offset)), ...);
		}

		T_Receipt::update(*blackboard, time, period, taken.frame != nullptr, taken.stamp, taken.rejected);
	}

private:
	static constexpr size_t size = (sizeof(typename Devices::T_Value) + ...);
	static constexpr size_t frame_size = share_header_t::size + size;

	//Unpacks the device's value from buffer, returns the bytes read.
	template <typename Device>
	size_t unpack(const uint8_t* const buffer)
	{
		typename Device::T_Value value = {};
		const size_t length = unpack_le(buffer, value);
		blackboard->template set<Device::name>(static_cast<decltype(blackboard->template get<Device::name>())>(value));
		return length;
	}

	T_Blackboard* blackboard;
	nano_t period;
	ShareLink::Receiver link;
};
