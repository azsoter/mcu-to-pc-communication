/*
* socket.h
*
*  Created on: Nov 20, 2020
*      Author: Andras Zsoter
*
*      Copyright (c) Andras Zsoter 2020-2025.
*
* Permission is hereby granted, free of charge, to any person obtaining a copy
* of this software and associated documentation files (the "Software"), to deal
* in the Software without restriction, including without limitation the rights
* to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
* copies of the Software, and to permit persons to whom the Software is
* furnished to do so, subject to the following conditions:
*
* The above copyright notice and this permission notice shall be included in
* all copies or substantial portions of the Software.
*
* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
* IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
* FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
* AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
* LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
* OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
* THE SOFTWARE.
*
*/

#ifndef SOCKET_H_
#define SOCKET_H_

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <sys/types.h>
#include <in.h>
#include <network_config.h>

// Socket domain constants.
#define AF_UNSPEC	 0
#define AF_LOCAL	 1
#define AF_INET		 2
#define AF_INET6	10

// Socket type constants.
#define SOCK_STREAM	 1
#define SOCK_DGRAM	 2
#define SOCK_RAW	 3

#define INADDR_ANY       (0)
#define INADDR_NONE      (-1)
#define INADDR_BROADCAST (-1)

#define INPORT_ANY 0


// #define MSG_DONTROUTE 0x0004
#define MSG_DONTWAIT    0x0040
#define MSG_WAITALL     0x0100

// setsockopt()
#define SOL_SOCKET      1

#define IPPROTO_ICMP    1
#define IPPROTO_TCP     6
#define IPPROTO_UDP    17

#define SO_KEEPALIVE    9
#define SO_LINGER      13

#define TCP_KEEPIDLE    4
#define TCP_KEEPINTVL   5
#define TCP_KEEPCNT     6

struct sockaddr
{
	uint16_t sa_family;
	uint8_t  sa_data[18];
};

struct in_addr
{
#if defined(NETWORK_IPV6_SUPPORTED)
	uint32_t s_padding[3];
#endif
	uint32_t s_addr;
};

struct in6_addr
{
	ip6_address_t s6_addr;
};

struct sockaddr_in
{
	uint16_t sin_family;
	uint16_t sin_port;
#if defined(NETWORK_IPV6_SUPPORTED)
	union {
		struct in6_addr sin6_addr;
#endif
		struct in_addr sin_addr;
#if defined(NETWORK_IPV6_SUPPORTED)
	};
#endif
	uint8_t sin_zero[8];
};

typedef uint32_t socklen_t;

// For setting the linger option.
struct linger
{
    int l_onoff;                // Non zero means linger.
    int l_linger;               // Linger time in seconds.
};

//
// All socket functions return API_Exxxx constants on failure (which are the same as errno Exxxx constants times -1).
// This is to avoid dealing with a per thread global errno and all the insanity it creates.
//
extern int socket(int domain, int type, int protocol);
extern int socket_bind(int sockfd, const struct sockaddr *addr, socklen_t addrlen);
extern int socket_connect(int sockfd, const struct sockaddr *addr, socklen_t addrlen, int flags);
extern ssize_t socket_send(int sockfd, const void *buf, size_t len, int flags);
extern ssize_t socket_recv(int sockfd, void *buf, size_t len, int flags);
extern int socket_close(int sockfd);

extern int getsockopt(int sockfd, int level, int optname, void *optval, socklen_t *optlen);
extern int setsockopt(int sockfd, int level, int optname, const void *optval, socklen_t optlen);

#if defined(NETWORK_TCP_SUPPORTED)
// These calls are only supported for TCP sockets.
extern int socket_listen(int sockfd, int backlog);
extern int socket_accept(int sockfd, struct sockaddr *addr, socklen_t *addrlen, int flags);
extern ssize_t socket_read_nonblocking(int fd, void *buf, size_t count);
extern ssize_t socket_read_blocking(int fd, void *buf, size_t count);
extern ssize_t socket_write_nonblocking(int fd, const void *buf, size_t count);
extern ssize_t socket_write_blocking(int fd, const void *buf, size_t count);
extern int socket_flush(int sockfd);
extern int socket_check_flushed(int sockfd);
extern int socket_shutdown(int sockfd, int how);

// Currently only shutting down the transmitter is implemented.
#define SHUT_WR 1
#endif

#if defined(NETWORK_UDP_SOCKET_INTERFACE_SUPPORTED)
// These calls are only supported for UDP sockets.
extern ssize_t socket_sendto(int sockfd, const void *buf, size_t len, int flags, const struct sockaddr *dest_addr, socklen_t addrlen);
extern ssize_t socket_recvfrom(int sockfd, void *buf, size_t len, int flags, struct sockaddr *src_addr, socklen_t *addrlen);
#endif

extern void socket_debug_print(int sd); // Just a debugging aid.

#ifdef __cplusplus
}
#endif

#endif /* SOCKET_H_ */
