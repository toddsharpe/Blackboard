#pragma once

#include <arpa/inet.h>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

/*
 * UDP on this computer: every socket uses the loopback interface, multicast groups included.
 */
namespace Udp
{
	struct endpoint_t
	{
		const char* address;
		uint16_t port;
	};

	//The most bytes a datagram carries: what its length field counts to, less the IP and UDP headers.
	constexpr size_t max_size = 65507;

	inline bool is_multicast(const in_addr address)
	{
		return (ntohl(address.s_addr) >> 28) == 0xE;
	}

	/*
	 * Sender.
	 */
	class Sender
	{
	public:
		constexpr Sender() :
			fd(-1)
		{

		}

		bool init(const endpoint_t& endpoint)
		{
			sockaddr_in address = {};
			address.sin_family = AF_INET;
			address.sin_port = htons(endpoint.port);
			if (inet_pton(AF_INET, endpoint.address, &address.sin_addr) != 1)
			{
				printf("Udp: %s isn't an address\n", endpoint.address);
				return false;
			}

			if (fd >= 0)
				close(fd);
			fd = socket(AF_INET, SOCK_DGRAM | SOCK_NONBLOCK, 0);
			if (fd < 0)
				return false;

			if (is_multicast(address.sin_addr))
			{
				in_addr loopback = {};
				loopback.s_addr = htonl(INADDR_LOOPBACK);
				const int on = 1;
				if (setsockopt(fd, IPPROTO_IP, IP_MULTICAST_IF, &loopback, sizeof(loopback)) != 0 ||
					setsockopt(fd, IPPROTO_IP, IP_MULTICAST_LOOP, &on, sizeof(on)) != 0)
					return false;
			}

			return connect(fd, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) == 0;
		}

		bool is_open() const
		{
			return fd >= 0;
		}

		bool write(const uint8_t* const buffer, const size_t length) const
		{
			return fd >= 0 && send(fd, buffer, length, 0) == static_cast<ssize_t>(length);
		}

	private:
		int fd;
	};

	/*
	 * Receiver. Never blocks: read returns 0 when nothing is waiting.
	 */
	class Receiver
	{
	public:
		constexpr Receiver() :
			fd(-1)
		{

		}

		bool init(const endpoint_t& endpoint)
		{
			in_addr group = {};
			if (inet_pton(AF_INET, endpoint.address, &group) != 1)
			{
				printf("Udp: %s isn't an address\n", endpoint.address);
				return false;
			}

			if (fd >= 0)
				close(fd);
			fd = socket(AF_INET, SOCK_DGRAM | SOCK_NONBLOCK, 0);
			if (fd < 0)
				return false;

			const int on = 1;
			if (setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on)) != 0)
				return false;

			const bool multicast = is_multicast(group);
			sockaddr_in address = {};
			address.sin_family = AF_INET;
			address.sin_port = htons(endpoint.port);
			address.sin_addr.s_addr = multicast ? htonl(INADDR_ANY) : group.s_addr;
			if (bind(fd, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) != 0)
			{
				printf("Udp: can't bind port %u\n", endpoint.port);
				return false;
			}

			if (multicast)
			{
				//Only this group's frames, though other sockets on the port may have joined others.
				ip_mreq membership = {};
				membership.imr_multiaddr = group;
				membership.imr_interface.s_addr = htonl(INADDR_LOOPBACK);
				const int off = 0;
				if (setsockopt(fd, IPPROTO_IP, IP_ADD_MEMBERSHIP, &membership, sizeof(membership)) != 0 ||
					setsockopt(fd, IPPROTO_IP, IP_MULTICAST_ALL, &off, sizeof(off)) != 0)
					return false;
			}

			return true;
		}

		bool is_open() const
		{
			return fd >= 0;
		}

		size_t read(uint8_t* const buffer, const size_t size) const
		{
			if (fd < 0)
				return 0;

			const ssize_t received = recv(fd, buffer, size, 0);
			return received > 0 ? static_cast<size_t>(received) : 0;
		}

	private:
		int fd;
	};
}
