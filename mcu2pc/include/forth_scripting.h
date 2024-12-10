/*
 * forth_scripting.h
 *
 *  Created on: Jan 23, 2021
 *      Author: Andras Zsoter andras.zsoter@aequorix.com
 *
 *      Copyright (c) Andras Zsoter 2020-2023. All rights reserved.
 */

#ifndef FORTH_SCRIPTING_H_
#define FORTH_SCRIPTING_H_

#include <forth.h>

#define FORTH_SCRIPT_OUTPUT_BUFFER_SIZE 4096
extern char script_output_buffer[FORTH_SCRIPT_OUTPUT_BUFFER_SIZE];

#define FORTH_SCRIPT_NUMBER_OF_CONTEXTS 1

#define FORTH_SCRIPT_CONTEXT_INDEX_HTTPD 0 // The first context (slot 0) is owned by the HTTPD.

extern int forth_scripting_init(unsigned int ix);
extern struct forth_runtime_context *forth_scripting_get_context_by_index(unsigned int ix);
extern void forth_scripting_reset_context(forth_runtime_context_t *ctx);
extern int forth_run_script(forth_runtime_context_t *ctx,
							const char *input, unsigned int input_length,
							char *output, unsigned int *output_length);
extern int forth_run_script_background(const char *input, unsigned int input_length,
										unsigned int dstack_cells, unsigned int rstack_cells);

extern int forth_scripting_emit(struct forth_runtime_context *ctx, char c);
extern int forth_scripting_write_str(struct forth_runtime_context *ctx, const char *str, forth_cell_t length);
extern int forth_scripting_send_cr(struct forth_runtime_context *ctx);

extern void forth_scripting_select_httpd(struct forth_runtime_context *ctx, void *caller_context);
extern void forth_scripting_select_cli(struct forth_runtime_context *ctx, void *caller_context);
extern void forth_scripting_select_script(struct forth_runtime_context *ctx, void *caller_context);

extern int forth_get_script_error_message(struct forth_runtime_context *ctx, int exception_code, char *output, unsigned int *output_length);

#endif /* FORTH_SCRIPTING_H_ */
