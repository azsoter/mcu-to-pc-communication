/*
* ip_parser.c
*
*  Created on: Sep 11, 2024
*      Author: Andras Zsoter andras.zsoter@aequorix.com
*
*      Copyright (c) Andras Zsoter 2024.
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

#include <network_config.h>
#include <string.h>
#include <stdint.h>
#include <in.h>
#include <net_utils.h>

int parse_ipv4_address(const char *dotted, const char *end, void *ip)
{
	int i;
	int digits;
	uint16_t b;
	uint32_t res = 0;

	if (dotted >= end)
	{
		return -1;
	}

	for (i = 0; i < 4; i++)
	{
		b = 0;
		digits = 0;
		while ((dotted < end) && ('0' <= *dotted) && ('9' >= *dotted))
		{
			b = (10 * b) + ((*dotted++) - '0');
			digits += 1;
			if (b > 0xFF)
			{
				return -1;
			}
		}

		if (0 == digits)
		{
			return -1;
		}

		res = (res << 8) + b;

		if (((i == 3) && (end != dotted)) || ((i != 3) && (end == dotted)))
		{
			return -1;
		}

		if ('.' == *dotted)
		{
			dotted += 1;
		}
		else
		{
			if (dotted != end)
			{
				return -1;
			}
		}
	}

	*(uint32_t *)ip = htonl(res);
	return 0;
}

int convert_hex_digit(char c)
{
	if (('0' <= c) && ('9' >= c))
	{
		return c - '0';
	}

	if (('a' <= c) && ('f' >= c))
	{
		return 10 + (c - 'a');
	}

	if (('A' <= c) && ('F' >= c))
	{
		return 10 + (c - 'A');
	}

	return -1;
}

int parse_ipv6_address(const char *str, const char *end, void *ip)
{
	uint16_t ip_segments[8] = { 0 };
	uint16_t segw;
	int digit;
	int digits = 0;
	int gap = -1;
	uint32_t seg = 0;
	int seg_index = 0;
	const char *last_separator = str;
	int i;

	if (str >= end)
	{
		return -1;
	}

	// If the input string starts with a colon it must have another colon after it.
	if (':' == *str)
	{
		last_separator = str;
		str += 1;
		if ((str >= end) || (':' != *str))
		{
			return -1;
		}
		gap = 0;
		last_separator = str;
		str += 1;
	}


	while(str < end)
	{
		digit = convert_hex_digit(*str);

		if (0 > digit)
		{
			if (':' == *str)
			{
				last_separator = str;

				if (0 == digits)
				{
					if (0 > gap)
					{
						gap = seg_index;
					}
					else
					{
						return -1;
					}
				}

				segw = (uint16_t)seg;

				ip_segments[seg_index++] = htons(segw);
				seg = 0;
				digits = 0;

				if (7 < seg_index)
				{
					return -1;
				}
			}
			else if ('.' == *str)
			{
				seg = 0;
				digits = 0;

				if (5 < seg_index)
				{
					return -1;
				}

				if ((0 > gap) && (seg_index < 6))
				{
					return -1;
				}

				if (0 == parse_ipv4_address(last_separator + 1, end, &seg))
				{
					seg = ntohl(seg);
					segw = (uint16_t)(seg >> 16);
					ip_segments[seg_index++] = htons(segw);
					segw = (uint16_t)seg;
					ip_segments[seg_index++] = htons(segw);
					break;
				}

				return -1;
			}
		}
		else
		{

			digits += 1;
			seg = digit + (16 * seg);

			if (seg > 0xFFFF)
			{
				return -1;
			}
		}

		str += 1;
	}

	if (0 != digits)
	{
		segw = (uint16_t)seg;
		ip_segments[seg_index++] = htons(segw);
	}

	if (gap >= 0)
	{
		for (i = 7; i >= gap; i--)
		{
			ip_segments[i] = ip_segments[seg_index - (8 - i)];
		}

		for (i = gap; i < seg_index; i++)
		{
			ip_segments[i] = 0;
		}
	}

	memcpy(ip, ip_segments, sizeof(ip_segments));
	return 0;
}

#if defined(NETWORK_IPV6_SUPPORTED) || defined(NETWORK_IPV4_SUPPORTED)
int parse_ip_address(const char *str, size_t length, ip_address_t *ip)
{
	ip_address_t ip_addr;
	const char *end = str + length;
	void *dst;
	int res;

	if ((0 == str) || (0 == ip) || (0 == length))
	{
		return -1;
	}

	memset(&ip_addr, 0, sizeof(ip_addr));

#if defined(NETWORK_IPV4_SUPPORTED)
#if defined(NETWORK_IPV6_SUPPORTED)
	dst = &(ip_addr.dwords[3]);
#else
	dst = &ip_addr;
#endif
	res = parse_ipv4_address(str, end, dst);
	if (0 == res)
	{
#if defined(NETWORK_IPV6_SUPPORTED)
		ip_addr.dwords[0] = IPV4_INSIDE_IPV6_0;
		ip_addr.dwords[1] = IPV4_INSIDE_IPV6_1;
		ip_addr.dwords[2] = IPV4_INSIDE_IPV6_2;
#endif
		*ip = ip_addr;
		return 0;
	}
#endif

#if defined(NETWORK_IPV6_SUPPORTED)
	dst = &ip_addr;
	res = parse_ipv6_address(str, end, dst);
	if (0 == res)
	{
		*ip = ip_addr;
		return 0;
	}
#endif

	return -1;
}

int parse_ip_address0(const char *str, ip_address_t *ip)
{
	if ((0 == str) || (0 == ip))
	{
		return -1;
	}

	return parse_ip_address(str, strlen(str), ip);
}
#endif

#if defined(IP_PARSER_TEST)
#include <printing.h>
#include <network.h>

#if defined(NETWORK_IPV4_SUPPORTED)
static int parse_dotted(const char *dotted, uint32_t *ip)
{
	return parse_ipv4_address(dotted, dotted + strlen(dotted), ip);
}

static void dotted_tst(const char *s)
{
	uint32_t ip = 0;
	int res = parse_dotted(s, &ip);
	PRINTF("%s, %d ", s, res);
	if (0 == res)
	{
		PRINTF("ip = %08x ", ntohl(ip));
		print_ip4_address(ntohl(ip), "parsed");
	}
	else
	{
		PUTS("\r\n");
	}
}
#endif

#if defined(NETWORK_IPV6_SUPPORTED)
static int parse_colons(const char *addr_str, void *ip)
{
	return parse_ipv6_address(addr_str, addr_str + strlen(addr_str), ip);
}

static void colon_tst(const char *s)
{
	uint16_t ip[8];
	int res = parse_colons(s, ip);
	PRINTF("%s %d\r\n", s, res);
	if (0 == res)
	{
		print_ip6_address((const ip6_address_t *)ip, "Parsed");
	}
}
#endif

void ip_parser_test(void)
{

	PRINTF("IP Parser Test: ----------\r\n");
#if defined(NETWORK_IPV4_SUPPORTED)
	dotted_tst("192.168.2.32");
	dotted_tst("192.168.2.");
	dotted_tst("192.168.2.32.1");
	dotted_tst(".192.168.2.32");
	dotted_tst(".192.168.2");
#endif

#if defined(NETWORK_IPV6_SUPPORTED)
	colon_tst("0:0:1::2:3456");
	colon_tst("::1:2:3456");
	colon_tst("1::2::3456");
	colon_tst("::ffff:1234:.192.168.1.2");
	colon_tst("ffff:1234.192.168.1.2");
	colon_tst("::ffff:1234.192.168.1.2");
	colon_tst("::ffff:1234:192.168.1.2");
	colon_tst("1:2:3:4:ffff:1234:192.168.1.2");
#endif
	PRINTF("<IP Parser Test ----------\r\n");
}
#endif
