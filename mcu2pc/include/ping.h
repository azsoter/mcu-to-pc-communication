/*
* ping.h
*
*  Created on: Dec 08, 2024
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

#ifndef PING_H_
#define PING_H_

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <network_config.h>

#if defined(CONFIG_INCLUDE_OUTGOING_PING)
#include <network.h>

extern int32_t ping(ip_address_t *ip, uint16_t seq_no, uint32_t timeout_ms);
extern void handle_incoming_echo_reply(network_packet_info_t *np, icmp_header_t *icmph);
extern int ping_init(void);

#endif // CONFIG_INCLUDE_OUTGOING_PING

#ifdef __cplusplus
}
#endif

#endif /* PING_H_ */
