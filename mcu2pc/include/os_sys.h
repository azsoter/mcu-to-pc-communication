/*
* os_sys.h
*
*  Created on: Aug 27, 2020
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

#ifndef OS_SYS_H_
#define OS_SYS_H_

#ifdef __cplusplus
extern "C" {
#endif

#include <mcu2pc_config.h>

#if defined(USE_JAEOS)
#include <rtos.h>
#include <rtos_queue.h>
#include <rtos_utils.h>

#define OS_SYS_DECLARE_CRITICAL_STATE() RTOS_SavedCriticalState(os_sys_SAVED_STATE)
#define OS_SYS_CRITICAL_ENTER() RTOS_EnterCriticalSection(os_sys_SAVED_STATE)
#define OS_SYS_CRITICAL_EXIT()  RTOS_ExitCriticalSection(os_sys_SAVED_STATE)

#define OS_SYS_TIMEOUT_FOREVER RTOS_TIMEOUT_FOREVER
#define OS_SYS_TIMEOUT_NO_WAIT 0
#define OS_SYS_MS_TO_TICKS(MS) RTOS_MS_TO_TICKS((MS))
#define OS_SYS_TICKS_TO_MS(TICKS) RTOS_TICKS_TO_MS((TICKS))
#define OS_SYS_TICKS_TO_SECONDS(TICKS) (((TICKS) + ((RTOS_TICKS_PER_SECOND) - 1)) / ((RTOS_TICKS_PER_SECOND)))
/*
typedef RTOS_EventHandle OS_SYS_EventHandle;

#define OS_SYS_CREATEEVENT(IH) RTOS_CreateEventHandle(&(IH))
#define OS_SYS_SIGNALEVENT(IH) RTOS_SignalEvent(&(IH))
#define OS_SYS_WAITFOREVENT(IH, TIMEOUT) RTOS_WaitForEvent(&(IH), (TIMEOUT))
*/

typedef RTOS_Semaphore OS_SYS_Semaphore;

#define OS_SYS_CREATESEMAPHORE(SH, INITIAL_COUNT) RTOS_CreateSemaphore(&(SH), (INITIAL_COUNT))
#define OS_SYS_POSTSEMAPHORE(SH) RTOS_PostSemaphore(&(SH))
#define OS_SYS_GETSEMAPHORE(SH, TIMEOUT) RTOS_GetSemaphore(&(SH), (TIMEOUT))
#define OS_SYS_RESETSEMAPHORE(S) RTOS_ResetSemaphore(&(S))

// The assumption is that queues hold items that are pointers to void.
typedef RTOS_Queue OS_SYS_Queue;

#define OS_SYS_CREATE_QUEUE(Q, BUFFER, MAX_ITEM_COUNT) RTOS_CreateQueue(&(Q), (BUFFER), (MAX_ITEM_COUNT))
#define OS_SYS_ENQUEUE(Q, ITEM, TIMEOUT) RTOS_Enqueue(&(Q), (ITEM), (TIMEOUT))
#define OS_SYS_DEQUEUE(Q, ITEM_P, TIMEOUT) RTOS_Dequeue(&(Q), (ITEM_P), (TIMEOUT))

typedef RTOS_Time OS_SYS_Time;

#define OS_SYS_GET_TIME_TICKS() RTOS_GetTime()

#define OS_SYS_DELAY(T) RTOS_Delay((T))

#define OS_SYS_MS_SLEEP(MS) RTOS_msSleep(MS)

#if defined(RTOS_USE_ASSERTS)
#define OS_SYS_ASSERT(COND) RTOS_ASSERT(COND)
#else
#define OS_SYS_ASSERT(COND) (void)0
#endif

#define OS_SYS_RESULT_OK RTOS_OK
#define OS_SYS_RESULT_TIMED_OUT RTOS_TIMED_OUT

#include <formatted_printing.h>
#define VSNPRINTF(STR, SIZE, FORMAT, AP) minimal_vsnprintf((STR), (SIZE), (FORMAT), (AP))

#elif defined(USE_POSIX)
// This section is intended for experiments running some of the protocols on a POSIX (Un*x) system
// to test them using only a PC.
//
// It may not be complete, it was not test4ed with an actual embedded Linux/Un*x system.
// It will likely not work under real life conditions as some of the macros are just stubs
// to allow code to compile.

#include <stdint.h>
#include <pthread.h>
#include <semaphore.h>
#include <unistd.h>

// Just make these do nothing for now.
#define OS_SYS_DECLARE_CRITICAL_STATE() (void)0
#define OS_SYS_CRITICAL_ENTER() (void)0
#define OS_SYS_CRITICAL_EXIT()  (void)0

#define OS_SYS_RESULT_OK 0
#define OS_SYS_RESULT_TIMED_OUT 1

typedef uint32_t OS_SYS_Time;

#define OS_SYS_TICKS_PER_SECOND 1000

#define OS_SYS_TIMEOUT_FOREVER 0xFFFFFFFF
#define OS_SYS_TIMEOUT_NO_WAIT 0
#define OS_SYS_MS_TO_TICKS(MS) ((999 + ((OS_SYS_TICKS_PER_SECOND) * (MS))) / 1000)
#define OS_SYS_TICKS_TO_MS(TICKS) (((1000 * (TICKS)) + (OS_SYS_TICKS_PER_SECOND) - 1) / (OS_SYS_TICKS_PER_SECOND))
#define OS_SYS_TICKS_TO_SECONDS(TICKS) (((TICKS) + ((OS_SYS_TICKS_PER_SECOND) - 1)) / ((OS_SYS_TICKS_PER_SECOND)))

#define OS_SYS_MS_SLEEP(MS) usleep(1000 * (useconds_t)(MS))
#define OS_SYS_DELAY(TICKS) OS_SYS_MS_SLEEP(TICKS)

typedef sem_t OS_SYS_Semaphore;
extern int os_sys_resetSemaphore(sem_t *sem);
extern int os_sys_getGemaphore(sem_t *sem, OS_SYS_Time timeout);
extern int os_sys_peekSemaphore(sem_t *sem);

#define OS_SYS_CREATESEMAPHORE(SH, INITIAL_COUNT) sem_init(&(SH), 0, (INITIAL_COUNT))
#define OS_SYS_POSTSEMAPHORE(SH) sem_post(&(SH))
#define OS_SYS_GETSEMAPHORE(SH, TIMEOUT) os_sys_getGemaphore(&(SH), (TIMEOUT))
#define OS_SYS_RESETSEMAPHORE(S) os_sys_resetSemaphore(&(S))
#define OS_SYS_PEEKSEMAPHORE(S) os_sys_peekSemaphore(&(S))

extern void os_sys_assertFailed(const char *condition, const char *file, const char *line, const char *function);
#define OS_SYS_MAKE_STR(X) #X
#define OS_SYS_ASSERT(COND)  (COND) ? (void)0 : os_sys_assertFailed(#COND, __FILE__, OS_SYS_MAKE_STR(__LINE__), __func__)

#include <os_sys_queue.h>

#define OS_SYS_CREATE_QUEUE(Q, BUFFER, MAX_ITEM_COUNT) os_sys_createQueue(&(Q), (BUFFER), (MAX_ITEM_COUNT))
#define OS_SYS_ENQUEUE(Q, ITEM, TIMEOUT) os_sys_enqueue(&(Q), (ITEM), (TIMEOUT))
#define OS_SYS_DEQUEUE(Q, ITEM_P, TIMEOUT) os_sys_dequeue(&(Q), (ITEM_P), (TIMEOUT))

extern OS_SYS_Time os_sys_get_time_ms(void);
#define OS_SYS_GET_TIME_TICKS() os_sys_get_time_ms()

#include <stdio.h>
#define VSNPRINTF(STR, SIZE, FORMAT, AP) vsnprintf((STR), (SIZE), (FORMAT), (AP))

#else
#error Unsupported OS, please create a section for it in this file.
#endif

#ifdef __cplusplus
}
#endif

#endif /* OS_SYS_H_ */
