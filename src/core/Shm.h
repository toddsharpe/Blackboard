#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/mman.h>
#include <unistd.h>

/*
 * Shared memory on this computer, between two programs or two parts of one.
 */
namespace Shm
{
	/*
	 * Triple Buffer. Three slots of so many bytes in a shared memory object, by which one writer passes its newest
	 * frame to one reader with neither waiting on the other. The writer fills the back slot and publishes it; the
	 * reader takes the newest published slot to the front. A frame the reader never took is simply replaced.
	 *
	 * The object is named for a service and laid out as Control's nodes lay theirs out, so either end can be one: the
	 * state, then the three slots end to end.
	 */
	class TripleBuffer
	{
		static_assert(std::atomic<uint8_t>::is_always_lock_free);

	public:
		constexpr TripleBuffer() :
			shared(),
			size()
		{

		}

		//Maps the service's object, with slots of this size, making it if neither end has yet.
		bool init(const char* service, const size_t size);

		bool is_open() const
		{
			return shared != nullptr;
		}

		//The slot the writer fills.
		uint8_t* back()
		{
			return slot_at(shared->back);
		}

		//Makes the back slot the newest, and takes another to fill.
		void publish()
		{
			shared->back = shared->middle.exchange(shared->back | fresh, std::memory_order_acq_rel) & slot;
		}

		//Brings the newest published slot to the front. False when nothing was published since the last take.
		bool take()
		{
			if ((shared->middle.load(std::memory_order_relaxed) & fresh) == 0)
				return false;

			shared->front = shared->middle.exchange(shared->front, std::memory_order_acq_rel) & slot;
			return true;
		}

		//The slot the reader reads.
		const uint8_t* front() const
		{
			return slot_at(shared->front);
		}

	private:
		static constexpr uint32_t magic = 0x33425254;
		static constexpr uint8_t slot = 0x3;
		static constexpr uint8_t fresh = 0x4;

		//Which slot is whose. The middle one is the newest published, marked fresh until it is taken.
		struct state_t
		{
			uint32_t magic;
			std::atomic<uint8_t> middle;
			uint8_t back;
			uint8_t front;
		};

		//The slots follow the state.
		uint8_t* slot_at(const uint8_t index) const
		{
			return reinterpret_cast<uint8_t*>(shared) + sizeof(state_t) + index * size;
		}

		state_t* shared;
		size_t size;
	};
}
