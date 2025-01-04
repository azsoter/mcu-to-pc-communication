/*
* Copyright (c) 2015-2024 Andras Zsoter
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

#ifndef FORTH_OS_H_
#define FORTH_OS_H_

#ifdef __cplusplus
extern "C" {
#endif

#include <os_sys.h>
#include <forth.h>

extern forth_cell_t forth_os_dictionary[FORTH_DICTIONARY_SIZE];

extern int forth_os_init(void);

#if defined(CONFIG_HAS_CLI)
extern void forth_uploaded_script(forth_runtime_context_t *ctx);
#endif

#if defined(CONFIG_INCLUDE_FORTH_TELNET)
extern void forth_telnet_server(void *p);
#endif

extern void forth_print_debug_reg(forth_runtime_context_t *ctx, forth_cell_t ix);
extern void forth_print_debug_regs(forth_runtime_context_t *ctx);

#if defined(FORTH_INCLUDE_BLOCKS)
extern int forth_init_blocks(void);
typedef struct forth_block_buffers forth_block_buffers_t;
extern forth_block_buffers_t forth_BLK_buffers;
#endif

#ifdef __cplusplus
}
#endif

#endif /* FORTH_OS_H_ */
