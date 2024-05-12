/*
 * printing.h
 *
 *  Created on: Oct 12, 2020
 *      Author: Andras Zsoter andras.zsoter@aequorix.com
 *
 *      Copyright (c) Andras Zsoter 2020-2024. All rights reserved.
 */

#ifndef PRINTING_H_
#define PRINTING_H_

#ifdef __cplusplus
extern "C" {
#endif

#include <os_sys.h>

#if defined(USE_JAEOS)
#include <formatted_printing.h>
#include <board.h>

//#define PRINTF(FORMAT,...) board_printf(FORMAT, __VA_ARGS__)
#define PRINTF(...) board_printf(__VA_ARGS__)
#define PUTS(S) Board_Puts((S))
#define PUTC(C) Board_Putc((C))

#define SNPRINTF(STR, S, ...) minimal_snprintf((STR), (S), __VA_ARGS__)

#elif defined(USE_POSIX)
#include <stdio.h>

#define PRINTF(...) printf(__VA_ARGS__)
#define PUTS(S) fputs((S), stdout)
#define PUTC(C) putchar((C))

#define SNPRINTF(STR, S, ...) snprintf((STR), (S), __VA_ARGS__)

#else
#error OS unknown.
#endif

extern void HexDump(const uint8_t *data, int length); // We need to find a permanent home for this.
#define HEXDUMP(ADDR, LEN) HexDump((const uint8_t *)(ADDR), (LEN))

#ifdef __cplusplus
}
#endif

#endif /* PRINTING_H_ */
