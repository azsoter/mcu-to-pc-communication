/*
* dns_internal.h
*
*  Created on: Sep 12, 2024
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
#ifndef DNS_INTERNAL_H_
#define DNS_INTERNAL_H_
#ifdef __cplusplus
extern "C" {
#endif

#include <network_config.h>

#if defined(NETWORK_DNS_SUPPORT)
#include <network.h>
#include <os_sys.h>

struct dns_server_entry
{
	ip_address_t ip;				// The IP address of the DNS server.
	const network_interface_t *net; // DNS server is only accessible through this interface.
	OS_SYS_Time	life_start;			// The start time when the entry was recorded.
	uint32_t lifetime;				// Lifetime in seconds.
};
typedef struct dns_server_entry dns_server_entry_t;

extern int retrieve_dns_server_by_index(int ix, dns_server_entry_t *entry);

#endif

#ifdef __cplusplus
}
#endif

#endif // DNS_INTERNAL_H_
