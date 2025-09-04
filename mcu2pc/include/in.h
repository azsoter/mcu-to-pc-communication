/*
* in.h
*
*  Created on: Nov 28, 2020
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

#ifndef IN_H_
#define IN_H_

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <network_config.h>

#if defined(LITTLE_ENDIAN)

#if defined ( __GNUC__ )
#define htonl(X) __builtin_bswap32(X)
#define htons(X) __builtin_bswap16(X)
#define ntohl(X) __builtin_bswap32(X)
#define ntohs(X) __builtin_bswap16(X)

#endif
#else // Big endian
#define htonl(X) (X)
#define htons(X) (X)
#define ntohl(X) (X)
#define ntohs(X) (X)
#endif

typedef uint32_t ip4_address_t;

PACKED_STRUCTURE(union ip6_address
{
	uint8_t  bytes[16];
	uint16_t words[8];
	uint32_t dwords[4];
});
typedef union ip6_address ip6_address_t;

typedef uint16_t in_port_t;

#if defined(NETWORK_IPV6_SUPPORTED)
extern const ip6_address_t ipv6_all_zeroes;
#define in6addr_any ipv6_all_zeroes
typedef ip6_address_t ip_address_t;
#else
typedef ip4_address_t ip_address_t;
#endif

#ifdef __cplusplus
}
#endif

#endif /* IN_H_ */
