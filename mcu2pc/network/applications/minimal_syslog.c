/*
* minimal_syslog.c
*
*  Created on: Sep 07, 2024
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

#include <string.h>
#include <stdarg.h>
#include <time.h>

#include <syslog.h>
#include <os_sys.h>
#include <managed_buffers.h>
#include <system_time.h>
#include <printing.h>
#include <network.h>
#include <net_interface.h>
#include <network_routing.h>

#if defined(SYSLOG_SUPPORT)

#define SYSLOG_SPACE 0x20
#define NILVALUE '-'

// static const char *syslog_nilvalue = "-";

#if 0
ip_address_t syslog_collector_address = { dwords: { 0, 0, 0, 0x0100007f } };
#else
ip_address_t syslog_collector_address = { dwords: { 0, 0, 0, 0x6901A8C0 } };
#endif

int format_vsyslog(char *start, int priority, const char *format, va_list ap)
{
	char *p;
	struct tm tms;
	system_time_t sys_time;
	time_t tim;
	int res;

	p = start;
	*p++ = '1';				// Syslog protocol version number.
	*p++ = SYSLOG_SPACE;	// Separator.

	// -------------------- First add a time stamp. -------------------------
	sys_time = get_system_time();
	tim = (time_t)(sys_time / 1000);
	gmtime_r(&tim, &tms);
	res = strftime(p, 64, "%FT%TZ", &tms);	// We should be able to do better than this, but for now it is OK. TODO: Use a reasonable size here.

	if (0 >= res)
	{
		*p++ = NILVALUE;
		*p++ = SYSLOG_SPACE;
	}
	else
	{
		p += res;
		*p++ = SYSLOG_SPACE;
	}
	// ----------------------------------------------------------------------
	// Hostname
	*p++ = NILVALUE;
	*p++ = SYSLOG_SPACE;
	// App-Name
	*p++ = NILVALUE;
	*p++ = SYSLOG_SPACE;
	// PROCID
	*p++ = NILVALUE;
	*p++ = SYSLOG_SPACE;
	// MSGID
	*p++ = NILVALUE;
	*p++ = SYSLOG_SPACE;
	// --------------------------------
	// Structured Data
	*p++ = NILVALUE;
	*p++ = SYSLOG_SPACE;
	// --------------------------------
	*p = 0;
	res = VSNPRINTF(p, 512, format, ap); // TODO: Use a reasonable size here.
	PUTS("SYSLOG: ");
	HEXDUMP(start, strlen(start));
	return strlen(start);
}

void vsyslog(int priority, const char *format, va_list ap)
{
	char *p;
	int len;
	int res;
	network_packet_info_t np = { 0 };
	buffer_header_t *mb;

	if (IP_EQ(syslog_collector_address, IP_ADDRESS_ZERO))
	{
		return; // Collector wasn't configured, there is nowhere to send the log message.
	}

	np.peer_ip = syslog_collector_address;
	np.is_ipv6 = is_ip_address_ipv6(&syslog_collector_address);
	res = populate_network_info_details(&np, ARP_RESPONSE_TIMEOUT_MS);

	if (0 != res)
	{
		return; // Failed to initialize network details, we can't actually send the log message.
	}

	np.protocol = IP_PROTOCOL_UDP;
	np.our_port = SYSLOG_UDP_PORT;
	np.peer_port = SYSLOG_UDP_PORT;

	np.payload_offset += np.net->net_udp_header_size;

	mb = GetPooledBuffer(OS_SYS_TIMEOUT_FOREVER);

	if (0 == mb)
	{
		return; // Could not grab a buffer to create the log message.
	}

	p = (char *)(mb->buffer);
	p+= np.payload_offset;

	len = format_vsyslog(p, priority, format, ap);

	add_all_headers_for_udp(mb->buffer, &np, len);
	mb->data = mb->buffer;
	mb->data_length = np.payload_offset + len;

	HEXDUMP(mb->data, mb->data_length);

	PRINTF("Syslog: Interface = %d\r\n", np.net->interface_type);

	print_all_low_level_headers(np.net, mb->buffer);

	res = NetInterface_Transmit_Buffer(&np, mb, ETHERNET_BUFFER_FULL_RETRIES);

	if (0 > res)
	{
		PRINTF("%s() res = %d\r\n", __FUNCTION__, res);
	}

	// ReleasePooledBuffer(mb, OS_SYS_TIMEOUT_FOREVER);
}

void syslog(int priority, const char *format, ...)
{
	va_list ap;
	va_start(ap, format);
	// network_verbose |= NETWORK_VERBOSE_UDP | NETWORK_VERBOSE_IP4;
	vsyslog(priority, format, ap);
	va_end(ap);
}

int ProcessIncomingSyslogMessage(network_packet_info_t *np, const char *message, int length, uint8_t *output, int output_length)
{
	int i;
	PUTS("Incoming Syslog Entry: ");
	for(i = 0; i < length; i++)
	{
		PUTC(message[i]);
	}
	PUTC('\r'); PUTC('\n');
	return 0;
}
#endif
