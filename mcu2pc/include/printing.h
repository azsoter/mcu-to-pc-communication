/*
* printing.h
*
*  Created on: Oct 12, 2020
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

extern void HexDump(const uint8_t *data, int length);
#define HEXDUMP(ADDR, LEN) HexDump((const uint8_t *)(ADDR), (LEN))

#ifdef __cplusplus
}
#endif

#endif /* PRINTING_H_ */
