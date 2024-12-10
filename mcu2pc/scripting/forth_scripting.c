/*
* forth_scripting.c
*
*  Created on: Jan 21, 2021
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

#include <string.h>

#include <forth_config.h>
#include <forth.h>
#include <forth_internal.h>
#include <forth_os.h>
#include <os_sys.h>
#include <printing.h>
#include <forth_scripting.h>

struct forth_runtime_context script_context[FORTH_SCRIPT_NUMBER_OF_CONTEXTS];
static forth_cell_t search_order[FORTH_SCRIPT_NUMBER_OF_CONTEXTS][FORTH_SEARCH_ORDER_SIZE];
static forth_cell_t scripting_data_stack[FORTH_SCRIPT_NUMBER_OF_CONTEXTS][FORTH_SCRIPTING_SP_SIZE];
static forth_cell_t scripting_return_stack[FORTH_SCRIPT_NUMBER_OF_CONTEXTS][FORTH_SCRIPTING_RP_SIZE];

int forth_scripting_emit(struct forth_runtime_context *ctx, char c)
{
	if (ctx->extra.fields.script.output_buffer_size > ctx->extra.fields.script.output_buffer_ix)
	{
		//PUTC(c);
		//PUTS("------------\r\n");
		ctx->extra.fields.script.output_buffer[ctx->extra.fields.script.output_buffer_ix++] = c;
		return 0;
	}
	return -1;
}

int forth_scripting_write_str(struct forth_runtime_context *ctx, const char *str, forth_cell_t length)
{
	forth_cell_t i;
	int res;
	for (i = 0; i < length; i++)
	{
		res = forth_scripting_emit(ctx, str[i]);
		if (0 > res)
		{
			return res;
		}
	}
	return 0;
}

int forth_scripting_send_cr(struct forth_runtime_context *ctx)
{
	ctx->terminal_col = 0;
	// return forth_scripting_write_str(ctx, "\r\n", 2);
	return ctx->write_string(ctx, "\r\n", 2);
}

static forth_scell_t forth_scripting_accept_str(struct forth_runtime_context *ctx, char *buffer, forth_cell_t length)
{
	return -1;
}

void forth_init_stacks(struct forth_runtime_context *ctx, forth_cell_t *sp, unsigned int dstack_cells, forth_cell_t *rp, unsigned int rstack_cells)
{

	   ctx->sp0 = &sp[dstack_cells - 1]; // rp - 1;
	   ctx->sp = ctx->sp0;
	   ctx->sp_max = ctx->sp0;
	   ctx->sp_min = sp;

	   ctx->rp0 = &rp[rstack_cells - 1]; //(rp + rstack_cells) - 1;
	   ctx->rp = ctx->rp0;
	   ctx->rp_max = ctx->rp0;
	   ctx->rp_min = rp;
}

// Reset the search order.
static void forth_scripting_reset_search_order(forth_runtime_context_t *ctx)
{
	//PRINTF("ctx->wordlists=%p ctx->wordlist_slots=%u ctx->dictionary=%p\r\n", ctx->wordlists, ctx->wordlist_slots, ctx->dictionary);
	forth_only(ctx);
	forth_also(ctx);
	forth_forth(ctx);
	forth_definitions(ctx);
}

//
// Reset the context that may have changed such as base, search order and stack depth.
//
void forth_scripting_reset_context(forth_runtime_context_t *ctx)
{
		ctx->rp = ctx->rp0;
		ctx->sp = ctx->sp0;

		ctx->throw_handler = 0;
		ctx->ip = 0;
		ctx->base = 10;

		(void)Forth_Try(ctx, forth_scripting_reset_search_order, "Init-Search-Order");
		//forth_scripting_reset_search_order(ctx);

		ctx->tib_count = 0;
		ctx->terminal_col = 0;
}

int forth_scripting_init(unsigned int ix)
{
	int res;
	struct forth_runtime_context *ctx;
	forth_context_init_data_t init_data = { 0 };

	OS_SYS_ASSERT(ix < FORTH_SCRIPT_NUMBER_OF_CONTEXTS);

	ctx = &script_context[ix];
    memset(ctx, 0, sizeof(struct forth_runtime_context));

	init_data.dictionary = (forth_dictionary_t *)forth_os_dictionary;
	init_data.data_stack = scripting_data_stack[ix];
	init_data.data_stack_cell_count = FORTH_SCRIPTING_SP_SIZE;
	init_data.return_stack = scripting_return_stack[ix];
	init_data.return_stack_cell_count = FORTH_SCRIPTING_RP_SIZE;
	init_data.search_order = search_order[ix];
	init_data.search_order_slots = FORTH_SEARCH_ORDER_SIZE;

    res = Forth_InitContext(ctx, &init_data);

    if (0 != res)
    {
    	PRINTF("forth_InitContext() has returned %d\r\n", res);
    	return res;
    }

    // forth_init_stacks(ctx, scripting_data_stack[ix], SCRIPTING_SP_SIZE, scripting_return_stack[ix], SCRIPTING_RP_SIZE);

    forth_scripting_reset_context(ctx);

   	ctx->terminal_width = 80;
   	ctx->terminal_height = 25;
   	ctx->write_string = &forth_scripting_write_str;
   	ctx->send_cr = &forth_scripting_send_cr;
    ctx->accept_string = &forth_scripting_accept_str;

#if defined(FORTH_INCLUDE_BLOCKS)
	ctx->block_buffers = &forth_BLK_buffers;
#endif
	return 0;
}

int forth_run_script(forth_runtime_context_t *ctx, const char *input, unsigned int input_length, char *output, unsigned int *output_length)
{
	forth_scell_t res;

	ctx->extra.fields.script.output_buffer = output;
	ctx->extra.fields.script.output_buffer_size = *output_length;
	*output_length = 0;
	ctx->extra.fields.script.output_buffer_ix = 0;
	//ctx->trace = 1;
	res = Forth(ctx, input, input_length, 1);
	*output_length = ctx->extra.fields.script.output_buffer_ix;

//	if (0 != res)
//	{
//		forth_PRINT_ERROR(ctx, res);
//	}

	return (int)res;
}

int forth_get_script_error_message(struct forth_runtime_context *ctx, int exception_code, char *output, unsigned int *output_length)
{
	ctx->extra.fields.script.output_buffer = output;
	ctx->extra.fields.script.output_buffer_size = *output_length;
	*output_length = 0;
	ctx->extra.fields.script.output_buffer_ix = 0;
	if ((0 != ctx->symbol_addr) && (0 != ctx->symbol_length))
	{
		(void)ctx->write_string(ctx, (const char *)(ctx->symbol_addr), ctx->symbol_length);
	}
	forth_PRINT_ERROR(ctx, exception_code);
	*output_length = ctx->extra.fields.script.output_buffer_ix;
	return 0;
}

struct forth_runtime_context *forth_scripting_get_context_by_index(unsigned int ix)
{
	if (ix < FORTH_SCRIPT_NUMBER_OF_CONTEXTS)
	{
		return &script_context[ix];
	}
	return 0;
}

void forth_scripting_select_httpd(struct forth_runtime_context *ctx, void *caller_context)
{
	ctx->extra.selector = FORTH_FEATURE_SELECTOR_HTTPD;
	ctx->extra.caller_context = caller_context;
}

void forth_scripting_select_cli(struct forth_runtime_context *ctx, void *caller_context)
{
	ctx->extra.selector = FORTH_FEATURE_SELECTOR_PACKETIZED_CLI;
	ctx->extra.caller_context = caller_context;
}

void forth_scripting_select_script(struct forth_runtime_context *ctx, void *caller_context)
{
	ctx->extra.selector = FORTH_FEATURE_SELECTOR_SCRIPT;
	ctx->extra.caller_context = caller_context;
}

// A version of the write_srt() function that prints to the default output.
//
int forth_scripting_write_str_default(struct forth_runtime_context *ctx, const char *str, forth_cell_t length)
{
	forth_cell_t i;

	for (i = 0; i < length; i++)
	{
		PUTC(str[i]);
	}
	return 0;
}

// Run a script "in the background" when we don't actually need to see the output.
// We just let it print to the default (serial) output, in case one needs to see it (for debugging or whatever).
//
int forth_run_script_background(const char *input, unsigned int input_length, unsigned int dstack_cells, unsigned int rstack_cells)
{
	forth_runtime_context_t rctx = { 0 };
	forth_cell_t dstack[dstack_cells];
	forth_cell_t rstack[rstack_cells];
	forth_cell_t search_order[FORTH_SEARCH_ORDER_SIZE] = { 0 };
	forth_context_init_data_t init_data = { 0 };
	int res;

	init_data.dictionary = (forth_dictionary_t *)forth_os_dictionary;
	init_data.data_stack = dstack;
	init_data.data_stack_cell_count = dstack_cells;
	init_data.return_stack = rstack;
	init_data.return_stack_cell_count = rstack_cells;
	init_data.search_order = search_order;
	init_data.search_order_slots = FORTH_SEARCH_ORDER_SIZE;

    res = Forth_InitContext(&rctx, &init_data);

    if (0 != res)
    {
    	PRINTF("forth_InitContext() has returned %d\r\n", res);
    	return res;
    }

   	rctx.terminal_width = 80;
   	rctx.terminal_height = 25;
   	rctx.write_string = forth_scripting_write_str_default;
   	rctx.send_cr = &forth_scripting_send_cr;
    rctx.accept_string = &forth_scripting_accept_str;

#if defined(FORTH_INCLUDE_BLOCKS)
	rctx.block_buffers = &forth_BLK_buffers;
#endif

    return Forth(&rctx, input, input_length, 1);
}

char script_output_buffer[FORTH_SCRIPT_OUTPUT_BUFFER_SIZE];

void forth_scripting_test(void)
{
	int res;
//	int i;
	unsigned int output_length = FORTH_SCRIPT_OUTPUT_BUFFER_SIZE;
	//char *cmd = "1 2 + .";
	char *cmd = ".( HTTP/1.1 200 OK ) cr .( Connection: close ) cr .( Content-Type: text/plain ) cr cr words";
	forth_scripting_init(0);
	res = forth_run_script(&script_context[0], cmd, strlen(cmd), script_output_buffer, &output_length);
	PRINTF("res = %d output_length = %d\r\n", res, output_length);
//	if (0 <= res)
//	{
//		for (i = 0; i < output_length; i++)
//		{
//			PUTC(script_output_buffer[i]);
//		}
	HEXDUMP((uint8_t *)script_output_buffer, output_length);
//	}
}
