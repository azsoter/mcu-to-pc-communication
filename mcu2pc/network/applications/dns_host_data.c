/*
* dns_host_data.c
*
*  Created on: Nov 21, 2024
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

#if defined(NETWORK_MDNS_SUPPORT) || defined(NETWORK_DNS_SUPPORT)
#include <string.h>
#include <ctype.h>
#include <os_sys.h>
#include <dns_internal.h>
#include <api_error.h>
#include <managed_buffers.h>
#include <buffer_utilities.h>

// The list of DNS queries that have not been answered yet.
dns_hostname_query_record_t dns_outstanding_hostname_queries[NETWORK_DNS_MAX_OUTSTANDING_REQUEST];

// Semaphores to signal that a particular query has been answered.
OS_SYS_Semaphore dns_query_event[NETWORK_DNS_MAX_OUTSTANDING_REQUEST];

// Locks for the HOSTNAME list.
// We don't currently have a hostname cache, so the latter only locks the query list.
OS_SYS_Semaphore dns_host_database_lock;


void dns_lock_host_list(void)
{
	OS_SYS_GETSEMAPHORE(dns_host_database_lock, RTOS_TIMEOUT_FOREVER);
}

void dns_unlock_host_list(void)
{
	OS_SYS_POSTSEMAPHORE(dns_host_database_lock);
}

// Get the host IP address out of an entry in the outstanding query list and
// free up the slot so it can be reused.
//
int dns_retrieve_query_result(int ix, ip_address_t *host_ip, uint32_t query_timeout_ms)
{
	int done = 0;
	int res;

	res = OS_SYS_GETSEMAPHORE(dns_query_event[ix], OS_SYS_MS_TO_TICKS(query_timeout_ms));
	// PRINTF("%s() res = %d\r\n", __FUNCTION__, res);

	dns_lock_host_list();
		if (OS_SYS_RESULT_OK == res)
		{
			if (!IP_EQ(dns_outstanding_hostname_queries[ix].ip, IP_ADDRESS_ZERO))
			{
				*host_ip = dns_outstanding_hostname_queries[ix].ip;
				done = 1;
			}
		}

		memset(&(dns_outstanding_hostname_queries[ix]), 0, sizeof(dns_hostname_query_record_t)); // Always delete query.
	dns_unlock_host_list();

	return done ? 0 : -1;
}

int dns_host_data_init(void)
{
	int i;

	OS_SYS_CREATESEMAPHORE(dns_host_database_lock, 1);

	for (i = 0; i < (NETWORK_DNS_MAX_OUTSTANDING_REQUEST); i++)
	{
		OS_SYS_CREATESEMAPHORE(dns_query_event[i], 0);
	}
	memset(dns_outstanding_hostname_queries, 0, sizeof(dns_outstanding_hostname_queries));
	return 0;
}
#endif
