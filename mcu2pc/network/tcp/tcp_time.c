/*
* tcp_time.c
*
*  Created on: Dec 5, 2020
*      Author: Andras Zsoter andras.zsoter@aequorix.com
*
*      Copyright (c) Andras Zsoter 2020-2022.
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

#include <stdint.h>
#include <tcp_internals.h>
#include <printing.h>

#undef NETWORK_VERBOSE

uint32_t tcp_trim_rto(uint32_t rto_ms)
{
	if (TCP_MIN_RTO_MS > rto_ms)
	{
		return TCP_MIN_RTO_MS;
	}

	if (TCP_MAX_RTO_MS < rto_ms)
	{
		return TCP_MAX_RTO_MS;
	}

	return rto_ms;
}

//
// Based on: https://tools.ietf.org/rfc/rfc6298.txt
//
void tcp_process_time_sample(tcp_connection_t *con, uint32_t r_ms)
{
	uint32_t d;
	uint32_t tmp;
	uint32_t g = OS_SYS_TICKS_TO_MS(1); // Clock granularity.
	uint32_t rto;

#if defined(NETWORK_VERBOSE)
	if (0 != (network_verbose & NETWORK_VERBOSE_TCP_RETRANSMISSION))
	{
		PRINTF("Incoming raw R = %u\r\n", r_ms);
	}
#endif

	r_ms = (0 == r_ms) ? 1 : r_ms;

	if (con->rtt_is_valid)
	{
		// SRTT <- R
		// RTTVAR <- R/2
		con->srtt_ms = r_ms;
		con->rttvar_ms = r_ms / 2;
	}
	else
	{

		// RTTVAR <- (1 - beta) * RTTVAR + beta * |SRTT - R'|
		// SRTT <- (1 - alpha) * SRTT + alpha * R'
		// Where beta = 1/4 and alpha = 1/8
		d = (con->srtt_ms < r_ms) ? (r_ms - con->srtt_ms) : (con->srtt_ms - r_ms);
		con->rttvar_ms = ((3 * con->rttvar_ms) + d) / 4;
		con->srtt_ms = ((7 * con->srtt_ms) + r_ms) / 8;
	}

	// RTO <- SRTT + max (G, K*RTTVAR)
	// Where K = 4
	tmp = 4 * con->rttvar_ms;
	rto = con->srtt_ms + ((g > tmp) ? g : tmp);
	con->rto_ms = tcp_trim_rto(rto);
#if defined(NETWORK_VERBOSE)
	if (0 != (network_verbose & NETWORK_VERBOSE_TCP_RETRANSMISSION))
	{
		PRINTF("TCP RTT: R = %u, SRTT = %u RTTVAR = %u RTO = %u\r\n", r_ms, con->srtt_ms, con->rttvar_ms, con->rto_ms);
	}
#endif
}

void tcp_back_off_rto(tcp_connection_t *con)
{
	con->rto_ms  = tcp_trim_rto(2 * con->rto_ms);

#if defined(NETWORK_VERBOSE)
	if (0 != (network_verbose & NETWORK_VERBOSE_TCP_RETRANSMISSION))
	{
		PRINTF("TCP Backing off RTO = %u\r\n", con->rto_ms);
	}
#endif
}
