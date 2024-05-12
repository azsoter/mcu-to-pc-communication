/*
 * remote_printing.c
 *
 *  Created on: Sep 24, 2020
 *      Author: Andras Zsoter andras.zsoter@aequorix.com
 *
 *      Copyright (c) Andras Zsoter 2020-2024. All rights reserved.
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
