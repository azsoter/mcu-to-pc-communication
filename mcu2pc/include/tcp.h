/*
* tcp.h
*
*  Created on: Nov 11, 2020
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

#ifndef TCP_H_
#define TCP_H_

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <network.h>

#define TCP_FLAG_FIN	    0x0001
#define TCP_FLAG_SYN	    0x0002
#define TCP_FLAG_RST	    0x0004
#define TCP_FLAG_PSH	    0x0008
#define TCP_FLAG_ACK	    0x0010
#define TCP_FLAG_URG	    0x0020
#define TCP_FLAG_DO_MASK	0xF000
#define TCP_FLAG_DO_SHIFT	12
#define TCP_FLAG_FLAGS_MASK	0x0FFF

#define TCP_OPTION_END       0 // End of options, length = 1
#define TCP_OPTION_NOOP      1 // Length = 1
#define TCP_OPTION_MSS       2 // Length = 4
#define TCP_OPTION_WS		 3 // Windows scale, Length = 3
#define TCP_OPTION_TIMESTAMP 8 // Length = 10

extern int process_tcp(network_packet_info_t *np, tcp_segment_header_t *tcph, int length, uint8_t *output, int output_length);
extern void print_tcp_segment_header(tcp_segment_header_t *tcph, char *label);
extern int tcp_init(void);
extern int tcp_periodic(void);

#ifdef __cplusplus
}
#endif

#endif /* TCP_H_ */
