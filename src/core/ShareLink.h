#pragma once

#include "core/Shm.h"
#include "core/Udp.h"
#include "core/share_header.h"
#include "core/time.h"
#include <cstddef>
#include <cstdint>

/*
 * Share Link. How a share's frames travel between two nodes: through a UDP endpoint, or through the shared memory of
 * a service's name. Every sender and receiver of a node uses these, so what a link does is in the program once,
 * however many shares the node has. What differs from share to share, its devices, stays with the share.
 */
namespace ShareLink
{
	/*
	 * Sender. Starts each frame with its header, and sends it once its devices are packed after that.
	 */
	class Sender
	{
	public:
		constexpr Sender() :
			spec(),
			period(1),
			sender(),
			shared()
		{

		}

		//Through shared memory it needs a whole frame's size, header and devices, which is what a slot holds.
		bool init(const Udp::endpoint_t& endpoint, const share_spec_t& spec, const nano_t period);
		bool init(const char* service, const share_spec_t& spec, const size_t size, const nano_t period);

		//Starts a frame where it is to be built, and returns that place: where the receiver will read it, through
		//shared memory, and otherwise the buffer given, which must hold a whole frame.
		uint8_t* begin(uint8_t* buffer, const nano_t time);

		//Sends the frame begin started, now so many bytes long.
		void send(const uint8_t* frame, const size_t length);

	private:
		share_spec_t spec;
		nano_t period;
		Udp::Sender sender;
		Shm::TripleBuffer shared;
	};

	//What a receiver took in one cycle: the newest frame that is the share's, if there was one, the sender's cycle
	//time in it, and how many frames arrived that weren't the share's.
	struct taken_t
	{
		const uint8_t* frame;
		nano_t stamp;
		uint32_t rejected;
	};

	/*
	 * Receiver. Takes the frames waiting, and gives the newest that is the share's.
	 */
	class Receiver
	{
	public:
		//The sender and the receiver run on their own clocks, so two frames can wait in one cycle. A frame is read
		//into room for a byte more than it, so a longer one shows.
		static constexpr size_t max_frames = 2;

		static constexpr size_t room(const size_t size)
		{
			return max_frames * (size + 1);
		}

		constexpr Receiver() :
			spec(),
			size(),
			receiver(),
			shared()
		{

		}

		//Size is a whole frame's, header and devices.
		bool init(const Udp::endpoint_t& endpoint, const share_spec_t& spec, const size_t size);
		bool init(const char* service, const share_spec_t& spec, const size_t size);

		bool is_open() const
		{
			return shared.is_open() || receiver.is_open();
		}

		//Takes the frames waiting. From a socket they are read into the buffer, which must have room(size) bytes; a
		//frame in shared memory is read where it is.
		taken_t take(uint8_t* buffer);

	private:
		share_spec_t spec;
		size_t size;
		Udp::Receiver receiver;
		Shm::TripleBuffer shared;
	};
}
