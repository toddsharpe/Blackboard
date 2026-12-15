#include "core/ShareLink.h"

bool ShareLink::Sender::init(const Udp::endpoint_t& endpoint, const share_spec_t& spec, const nano_t period)
{
	this->spec = spec;
	this->period = period;
	return sender.init(endpoint);
}

bool ShareLink::Sender::init(const char* const service, const share_spec_t& spec, const size_t size, const nano_t period)
{
	this->spec = spec;
	this->period = period;
	return shared.init(service, size);
}

uint8_t* ShareLink::Sender::begin(uint8_t* const buffer, const nano_t time)
{
	uint8_t* const frame = shared.is_open() ? shared.back() : buffer;
	share_header_t::pack(frame, spec, time, static_cast<uint64_t>(time / period));
	return frame;
}

void ShareLink::Sender::send(const uint8_t* const frame, const size_t length)
{
	if (shared.is_open())
		shared.publish();
	else if (sender.is_open())
		sender.write(frame, length);
}

bool ShareLink::Receiver::init(const Udp::endpoint_t& endpoint, const share_spec_t& spec, const size_t size)
{
	this->spec = spec;
	this->size = size;
	return receiver.init(endpoint);
}

bool ShareLink::Receiver::init(const char* const service, const share_spec_t& spec, const size_t size)
{
	this->spec = spec;
	this->size = size;
	if (!shared.init(service, size))
		return false;

	//Drops a frame left by an earlier run.
	shared.take();
	return true;
}

ShareLink::taken_t ShareLink::Receiver::take(uint8_t* const buffer)
{
	//Only the newest frame waits in shared memory. It is the share's unless another build of the sender wrote it.
	if (shared.is_open())
	{
		if (!shared.take())
			return { nullptr, 0, 0 };

		if (!share_header_t::matches(shared.front(), spec))
			return { nullptr, 0, 1 };

		return { shared.front(), share_header_t::stamp(shared.front()), 0 };
	}

	//Each frame is read where the last good one isn't, so the newest good one is kept.
	taken_t taken = { nullptr, 0, 0 };
	uint8_t* target = buffer;
	for (size_t i = 0; i < max_frames; i++)
	{
		const size_t length = receiver.read(target, size + 1);
		if (length == 0)
			break;

		if (length != size || !share_header_t::matches(target, spec))
		{
			taken.rejected++;
			continue;
		}

		taken.frame = target;
		taken.stamp = share_header_t::stamp(target);
		target = target == buffer ? buffer + size + 1 : buffer;
	}

	return taken;
}
