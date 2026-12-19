/*
* network_buffers.c
*
*  Created on: Dec 16, 2026
*      Author: Andras Zsoter
*
*      Copyright (c) Andras Zsoter 2026.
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

// An interface to handle physical transmit buffers wrapped into managed buffer structures.

#include <network_buffers.h>
#include <ethernet.h>

buffer_header_t *GetNetworkTransmitBuffer(network_interface_t *net, OS_SYS_Time timeout)
{
	buffer_header_t *mb;

	if (0 == net)
	{
		return (buffer_header_t *)0;
	}

	switch(net->interface_type)
	{
#if defined(NETWORK_ETHERNET_SUPPORTED) && defined(NETWORK_PROTOCOLS_USE_HW_TX_BUFFERS)
		case NetIF_Ethernet:
			mb = Ethernet_Get_Transmit_Buffer(net, timeout);
			break;
#endif
		case NetIF_Undefined:
			mb = 0;
			break;
		default:
			mb = GetPooledBuffer(timeout);
			break;
	}

	return mb;
}

int ReleaseNetworkTransmitBuffer(network_interface_t *net, buffer_header_t *mb, OS_SYS_Time timeout)
{
	int res;

	if (0 == mb)
	{
		return -1;
	}

	if (MANAGED_BUFFER_TAG_POOLED == mb->tag)
	{
		return ReleasePooledBuffer(mb, timeout);
	}

	if (0 == net)
	{
		return -1;
	}

	switch(net->interface_type)
	{
#if defined(NETWORK_ETHERNET_SUPPORTED) && defined(NETWORK_PROTOCOLS_USE_HW_TX_BUFFERS)
		case NetIF_Ethernet:
			res = Ethernet_Release_Transmit_Buffer(net, mb, timeout);
			break;
#endif
		default:
			res = -1;
			break;
	}
	return res;

}
