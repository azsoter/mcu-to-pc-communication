/*
* dhcp.h
*
*  Created on: Oct 23, 2020
*      Author: Andras Zsoter andras.zsoter@aequorix.com
*
*      Copyright (c) Andras Zsoter 2020-2024.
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

#ifndef DHCP_H_
#define DHCP_H_

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <network_config.h>

#if defined(NETWORK_ETHERNET_SUPPORTED) && defined(NETWORK_IPV4_DHCP_SUPPORTED) && defined(NETWORK_IPV4_SUPPORTED)

#define DHCP_CLIENT_PORT 68
#define DHCP_SERVER_PORT 67

// https://en.wikipedia.org/wiki/Dynamic_Host_Configuration_Protocol

PACKED_STRUCTURE(struct dhcp_header
{
	uint8_t  op;
	uint8_t  htype;
	uint8_t  hlen;
	uint8_t  hops;
	uint32_t xid;
	uint16_t secs;
	uint16_t flags;
	uint32_t ciaddr;	// Client IP address.
	uint32_t yiaddr;	// Your IP address.
	uint32_t siaddr;	// Server IP address.
	uint32_t giaddr;	// Gateway IP address.
	uint8_t  chaddr[16]; // Client hardware address.
	uint8_t  sname[64];  // BOOTP Server host name.
	uint8_t  fname[128]; // BOOTP file name.
	uint8_t  options[312];
});

typedef struct dhcp_header dhcp_header_t;

#if defined(NETWORK_DNS_SUPPORT) && !defined(DHCP_DNS_SLOTS)
#define DHCP_DNS_SLOTS 2
#endif

struct dhcp_info
{
	ip4_address_t my_ipaddress;
	ip4_address_t netmask;
	ip4_address_t router_ipaddress;
	ip4_address_t server_ipaddress;
#if defined(NETWORK_DNS_SUPPORT)
	ip4_address_t dns_address[DHCP_DNS_SLOTS];
#endif
	uint32_t lease_time;		// Seconds
	uint32_t lease_start;		// Seconds
	uint32_t periodic_spacing; 	// Seconds
	ethernet_mac_address_t server_mac;
};
typedef struct dhcp_info dhcp_info_t;

#define DHCP_OP_REQUEST  1
#define DHCP_OP_RESPONSE 2

#define DHCP_HTYPE_ETHERNET 1

// https://en.wikipedia.org/wiki/Dynamic_Host_Configuration_Protocol
#define DHCP_OPTION_PAD						 0
#define DHCP_OPTION_SUBNET_MASK  	  		 1
#define DHCP_OPTION_ROUTER       	  		 3
#define DHCP_OPTION_DNS						 6
#define DHCP_OPTION_REQUESTED_IP_ADDRESS	50
#define DHCP_OPTION_IP_ADDRESS_LEASE_TIME   51
#define DHCP_OPTION_DHCP_MESSAGE_TYPE		53
#define DHCP_OPTION_SERVER_IDENTIFIER		54
#define DHCP_OPTION_PARAMETER_REQUEST_LIST 	55
#define DHCP_OPTION_CLIENT_IDENTIFIER		61
#define DHCP_OPTION_END					   255


#define DHCP_OPTION_DHCPDISCOVER 	1
#define DHCP_OPTION_DHCPOFFER		2
#define DHCP_OPTION_DHCPREQUEST		3
#define DHCP_OPTION_DHCPDECLINE		4
#define DHCP_OPTION_DHCPACK			5
#define DHCP_OPTION_DHCPNAK			6
#define DHCP_OPTION_DHCPRELEASE		7
#define DHCP_OPTION_DHCPINFORM		8

/******************************************************************************
// From https://tools.ietf.org/html/rfc2131
--------                               -------
|        | +-------------------------->|       |<-------------------+
| INIT-  | |     +-------------------->| INIT  |                    |
| REBOOT |DHCPNAK/         +---------->|       |<---+               |
|        |Restart|         |            -------     |               |
--------  |  DHCPNAK/     |               |                        |
   |      Discard offer   |      -/Send DHCPDISCOVER               |
-/Send DHCPREQUEST         |               |                        |
   |      |     |      DHCPACK            v        |               |
-----------     |   (not accept.)/   -----------   |               |
|           |    |  Send DHCPDECLINE |           |                  |
| REBOOTING |    |         |         | SELECTING |<----+            |
|           |    |        /          |           |     |DHCPOFFER/  |
-----------     |       /            -----------   |  |Collect     |
   |            |      /                  |   |       |  replies   |
DHCPACK/         |     /  +----------------+   +-------+            |
Record lease, set|    |   v   Select offer/                         |
timers T1, T2   ------------  send DHCPREQUEST      |               |
   |   +----->|            |             DHCPNAK, Lease expired/   |
   |   |      | REQUESTING |                  Halt network         |
   DHCPOFFER/ |            |                       |               |
   Discard     ------------                        |               |
   |   |        |        |                   -----------           |
   |   +--------+     DHCPACK/              |           |          |
   |              Record lease, set    -----| REBINDING |          |
   |                timers T1, T2     /     |           |          |
   |                     |        DHCPACK/   -----------           |
   |                     v     Record lease, set   ^               |
   +----------------> -------      /timers T1,T2   |               |
              +----->|       |<---+                |               |
              |      | BOUND |<---+                |               |
 DHCPOFFER, DHCPACK, |       |    |            T2 expires/   DHCPNAK/
  DHCPNAK/Discard     -------     |             Broadcast  Halt network
              |       | |         |            DHCPREQUEST         |
              +-------+ |        DHCPACK/          |               |
                   T1 expires/   Record lease, set |               |
                Send DHCPREQUEST timers T1, T2     |               |
                to leasing server |                |               |
                        |   ----------             |               |
                        |  |          |------------+               |
                        +->| RENEWING |                            |
                           |          |----------------------------+
                            ----------
         Figure 5:  State-transition diagram for DHCP clients
*******************************************************************************/


#define DHCP_STATE_INIT_REBOOT		0
#define DHCP_STATE_INIT				1
#define DHCP_STATE_SELECTING		2
#define DHCP_STATE_REQUESTING		3
#define DHCP_STATE_BOUND			4

// For fall-back link local address selection
#define AUTO_IP_PROBE_WAIT           1000 // ms  (initial random delay)
#define AUTO_IP_PROBE_NUM            3 	  //     (number of probe packets)
#define AUTO_IP_PROBE_MIN            1000 // ms  (minimum delay till repeated probe)
#define AUTO_IP_PROBE_MAX            2000 // ms  (maximum delay till repeated probe)
#define AUTO_IP_ANNOUNCE_WAIT        2000 // ms  (delay before announcing)
#define AUTO_IP_ANNOUNCE_NUM         2 //         (number of announcement packets)
#define AUTO_IP_ANNOUNCE_INTERVAL    2000 // ms  (time between announcement packets)
#define AUTO_IP_MAX_CONFLICTS       10 //         (max conflicts before rate limiting)
#define AUTO_IP_RATE_LIMIT_INTERVAL 60000 // ms  (delay between successive attempts)
#define AUTO_IP_DEFEND_INTERVAL     10000 // ms  (minimum interval between defensive ARPs).
// ------------------------------------------------------------------------------------------
extern int process_dhcp_packet(network_packet_info_t *np, dhcp_header_t *header, int length, uint8_t *output, int output_length);
//extern int dhcp_send_discover(void);
extern void dhcp_negotiation(network_interface_t *net);
extern void dhcp_periodic(network_interface_t *net);

#endif // defined(NETWORK_ETHERNET_SUPPORTED) && defined(NETWORK_IPV4_DHCP_SUPPORTED) && defined(NETWORK_IPV4_SUPPORTED)

#ifdef __cplusplus
}
#endif

#endif /* DHCP_H_ */
