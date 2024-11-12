/*
* apipa.h
*
*  Created on: Nov 12, 2024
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

#ifndef APIPA_H_
#define APIPA_H_

#ifdef __cplusplus
extern "C" {
#endif

#include <network_config.h>

#if defined(NETWORK_ETHERNET_SUPPORTED) && defined(NETWORK_IPV4_SUPPORTED)
#include <stdint.h>
#include <network.h>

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

extern int auto_config_check_if_arp_succeded(const network_interface_t *net);
extern void auto_config_link_local_ipv4(network_interface_t *net);

#endif // #if defined(NETWORK_ETHERNET_SUPPORTED) && defined(NETWORK_IPV4_SUPPORTED)
#ifdef __cplusplus
}
#endif

#endif /* APIPA_H_ */
