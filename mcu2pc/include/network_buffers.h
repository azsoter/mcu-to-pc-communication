/*
* network_buffers.h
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

#ifndef NETWORK_BUFFERS_H
#define NETWORK_BUFFERS_H

#ifdef __cplusplus
extern "C" {
#endif

#include <managed_buffers.h>
#include <network.h>

// Get a buffer preferred for building a packet to transmit on a network interface.
// If the buffers used by the hardware are managed in some way one of those shoudl be returned,
// otherwise just get a managed buffer from the pool.
extern buffer_header_t *GetNetworkTransmitBuffer(network_interface_t *net, OS_SYS_Time timeout);

// Release a transmit buffer that was returned by GetNetworkTransmitBuffer().
extern int ReleaseNetworkTransmitBuffer(network_interface_t *net, buffer_header_t *mb, OS_SYS_Time timeout);

#ifdef __cplusplus
}
#endif

#endif /* NETWORK_BUFFERS_H */

