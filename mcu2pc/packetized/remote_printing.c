/*
* remote_printing.c
*
*  Created on: Sep 24, 2020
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

#include <os_sys.h>
#include <packetized.h>
#include <remote_printing.h>
#include <stdarg.h>

#if defined(USE_JAEOS)
#include <formatted_printing.h>
#define VSNPRINTF(STR, SIZE, FORMAT, AP) minimal_vsnprintf((STR), (SIZE), (FORMAT), (AP))
#elif defined(USE_POSIX)
#include <stdio.h>
#define VSNPRINTF(STR, SIZE, FORMAT, AP) vsnprintf((STR), (SIZE), (FORMAT), (AP))
#else
#error OS unknown.
#endif

static char remote_print_buffer[256];
OS_SYS_Semaphore remotePrintBufferLock;

int debug_printf(PacketizedProtoHandler_t *pph, const char *format, ...)
{
	va_list ap;
	int res;
	OS_SYS_GETSEMAPHORE(remotePrintBufferLock, OS_SYS_TIMEOUT_FOREVER);
		va_start(ap, format);
		res = VSNPRINTF(remote_print_buffer, sizeof(remote_print_buffer), format, ap);
		va_end(ap);
		packetized_SendDebugPrint(pph, remote_print_buffer);
	OS_SYS_POSTSEMAPHORE(remotePrintBufferLock);
	return res;
}

int error_printf(PacketizedProtoHandler_t *pph, const char *format, ...)
{
	va_list ap;
	int res;
	OS_SYS_GETSEMAPHORE(remotePrintBufferLock, OS_SYS_TIMEOUT_FOREVER);
		va_start(ap, format);
		res = VSNPRINTF(remote_print_buffer, sizeof(remote_print_buffer), format, ap);
		va_end(ap);
		packetized_SendErrorPrint(pph, remote_print_buffer);
	OS_SYS_POSTSEMAPHORE(remotePrintBufferLock);
	return res;
}

int remote_printf(PacketizedProtoHandler_t *pph, const char *format, ...)
{
	va_list ap;
	int res;
	OS_SYS_GETSEMAPHORE(remotePrintBufferLock, OS_SYS_TIMEOUT_FOREVER);
		va_start(ap, format);
		res = VSNPRINTF(remote_print_buffer, sizeof(remote_print_buffer), format, ap);
		va_end(ap);
		packetized_SendPrint(pph, remote_print_buffer);
	OS_SYS_POSTSEMAPHORE(remotePrintBufferLock);
	return res;
}

int RemotePrintingInit(void)
{
	return OS_SYS_CREATESEMAPHORE(remotePrintBufferLock, 1);
}
