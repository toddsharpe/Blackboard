#pragma once

#include <arpa/inet.h>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

//The node's name, which its program defines.
extern const char node_name[];

/*
 * The link from a node's board to the sim node, which flies the rocket. A board sends what its node drives as one
 * datagram with the node's name in front, and takes the newest datagram the sim sent back: what its node senses.
 */
namespace SimLink
{
	inline constexpr uint16_t port = 27900;
	inline constexpr size_t name_size = 8;
	inline constexpr size_t max_size = 1024;

	inline int open()
	{
		static int fd = -1;
		if (fd >= 0)
			return fd;

		fd = socket(AF_INET, SOCK_DGRAM | SOCK_NONBLOCK, 0);
		if (fd < 0)
			return -1;

		sockaddr_in sim = {};
		sim.sin_family = AF_INET;
		sim.sin_port = htons(port);
		sim.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
		if (connect(fd, reinterpret_cast<const sockaddr*>(&sim), sizeof(sim)) != 0)
		{
			close(fd);
			fd = -1;
		}

		return fd;
	}

	inline bool send(const void* const data, const size_t size)
	{
		const int fd = open();
		if (fd < 0 || size > max_size - name_size)
			return false;

		//The name, and zeros to the end of its place.
		uint8_t frame[max_size] = {};
		memcpy(frame, node_name, strnlen(node_name, name_size - 1));
		memcpy(&frame[name_size], data, size);
		return ::send(fd, frame, name_size + size, 0) == static_cast<ssize_t>(name_size + size);
	}

	//Takes the newest datagram of this size, if any waits.
	inline bool receive(void* const data, const size_t size)
	{
		const int fd = open();
		if (fd < 0)
			return false;

		bool received = false;
		uint8_t frame[max_size];
		for (int i = 0; i < 64; i++)
		{
			const ssize_t length = recv(fd, frame, sizeof(frame), 0);
			if (length < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
				break;
			if (length != static_cast<ssize_t>(size))
				continue;

			memcpy(data, frame, size);
			received = true;
		}

		return received;
	}

	template <typename T>
	bool send(const T& value)
	{
		return send(&value, sizeof(T));
	}

	template <typename T>
	bool receive(T& value)
	{
		return receive(&value, sizeof(T));
	}
}
