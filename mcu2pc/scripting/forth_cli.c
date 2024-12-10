/*
* forth_cli.c
*
*  Created on: Feb 15, 2021
*      Author: Andras Zsoter andras.zsoter@aequorix.com
*
*      Copyright (c) Andras Zsoter 2021-2024.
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
#include <os_sys.h>

#if defined(CONFIG_HAS_CLI) && defined(CONFIG_CLI_FORTH)
#include <forth.h>
#include <forth_internal.h>
#include <forth_os.h>
#include <forth_scripting.h>
#include <printing.h>
#include <packetized.h>

// Command line interpreter

static OS_SYS_Semaphore semCli;
static OS_SYS_Semaphore cliBufferLock;
static uint8_t cli_cmd = 0;

// ------------------------------------------------------
#define FORTH_SEARCH_ORDER_SIZE 32 /* Perhaps move this to some header file at one point. */

#define CLI_RS_SIZE 32
#define CLI_DS_SIZE 64
#define CLI_OUTPUT_BUFFER_SIZE 512

struct forth_runtime_context cli_context;
static forth_cell_t search_order[FORTH_SEARCH_ORDER_SIZE];
static forth_cell_t cli_data_stack[CLI_DS_SIZE];
static forth_cell_t cli_return_stack[CLI_RS_SIZE];
static uint8_t uploaded_script_buffer[8096];
static uint32_t uploaded_script_length = 0;
// -----------------------------------------------------------------------------------------------------------------------------------
static forth_scell_t forth_cli_accept_str(forth_runtime_context_t *ctx, char *buffer, forth_cell_t length)
{
	uint32_t res;

	if (ctx->extra.fields.cli.input_consumed)
	{
		return -1;
	}

	res = (length < ctx->tib_count) ? length : ctx->tib_count;

	ctx->extra.fields.cli.input_consumed = 1;
	return res;

}
// -----------------------------------------------------------------------------------------------------------------------------------
PacketizedProtoHandler_t *forth_get_protocol_handler(forth_runtime_context_t *ctx)
{
	if (FORTH_FEATURE_SELECTOR_PACKETIZED_CLI == ctx->extra.selector)
	{
		return (PacketizedProtoHandler_t *)(ctx->extra.caller_context);
	}
	return 0;
}
// -----------------------------------------------------------------------------------------------------------------------------------
//
// Reset the context that may have changed such as base, search order and stack depth.
//
void forth_cli_reset_context(forth_runtime_context_t *ctx)
{
		ctx->rp = ctx->rp0;
		ctx->sp = ctx->sp0;

		ctx->throw_handler = 0;
		ctx->ip = 0;
		ctx->base = 10;

		ctx->tib_count = 0;
		ctx->terminal_col = 0;
}

static char output_buffer[CLI_OUTPUT_BUFFER_SIZE];

static int forth_send_cli_response(forth_runtime_context_t *ctx, char *output, uint32_t length, int ack)
{
	int res;
	PacketHeader_t header;

	if (ack)
	{
		packetized_MakeReply(&header, PACKET_ROUTING_COMMAND, PACKET_TYPE_COMMAND_CLI, length);
	}
	else
	{
		packetized_MakeNackError(&header, PACKET_ROUTING_COMMAND, PACKET_TYPE_COMMAND_CLI, length);
	}

	res = packetized_SendPacket((PacketizedProtoHandler_t *)(ctx->extra.caller_context), &header, (const uint8_t *)output);

	return res;
}

static int forth_run_input_cmd(forth_runtime_context_t *ctx)
{
	int res;
	unsigned int output_length;
	forth_cell_t cnt = ctx->tib_count;
	void *cc = ctx->extra.caller_context;
	int ack = 1;

	forth_scripting_reset_context(ctx);
	forth_scripting_select_cli(ctx, cc);
	ctx->write_string = &forth_scripting_write_str;
	ctx->send_cr = &forth_scripting_send_cr;

	output_length = CLI_OUTPUT_BUFFER_SIZE;
	res = forth_run_script(ctx, ctx->tib, cnt, output_buffer, &output_length);
	//PRINTF("res = %d output_length = %u\r\n", res, output_length);

	if (0 > res)
	{
		ack = 0;
		output_length = CLI_OUTPUT_BUFFER_SIZE;
		res = forth_get_script_error_message(ctx, res, output_buffer, &output_length);
		//PRINTF("ERR: res = %d\r\n", res);
		if (0 != res)
		{
			output_buffer[0] = 0;
			strcat(output_buffer, "Failed to retrieve error message!");
			output_length = strlen(output_buffer);
		}
	}

	res = forth_send_cli_response(ctx, output_buffer, (uint32_t)output_length, ack);
	return res;
}
// ------------------------------------------------------------------------------------------------------
#if 0
static int forth_cli_write_str(forth_runtime_context_t *ctx, const char *str, forth_cell_t length)
{
	int res;
#if 0
	int i;
	for (i = 0; i < length; i++)
	{
		Board_Putc(str[i]);
	}
#endif
	PacketHeader_t header;
	packetized_MakeHeader(&header, PACKET_ROUTING_SYSTEM, PACKET_TYPE_SYSTEM_STDOUT_PRINT, length);
	res = packetized_SendPacket((PacketizedProtoHandler_t *)(ctx->extra.caller_context), &header, (const uint8_t *)str);

	if (0 > res)
	{
		PRINTF("%s(): packetized_SendPacket() has returned %d\r\n", __FUNCTION__, res);
	}

	return res;
//	(void)res; // Here we ignore if sending the packet with the output has failed.
//	return 0;
}

static int forth_cli_send_cr(forth_runtime_context_t *ctx)
{
	ctx->terminal_col = 0;
	// return forth_cli_write_str(ctx, "\r\n", 2);
	return ctx->write_string(ctx, "\r\n", 2);
}
#else
static int forth_cli_flush_output(forth_runtime_context_t *ctx)
{
	PacketHeader_t header;
	forth_cell_t length = ctx->extra.fields.cli.output_buffer_ix;
	int res;

	if (0 == length)
	{
		return 0;
	}

	packetized_MakeHeader(&header, PACKET_ROUTING_SYSTEM, PACKET_TYPE_SYSTEM_STDOUT_PRINT, length);
	res = packetized_SendPacket((PacketizedProtoHandler_t *)(ctx->extra.caller_context), &header, (uint8_t *)output_buffer);
	ctx->extra.fields.cli.output_buffer_ix = 0;

	if (0 > res)
	{
		PRINTF("%s(): packetized_SendPacket() has returned %d\r\n", __FUNCTION__, res);
		return -1;
	}

	return 0;
}

static int forth_cli_write_str(forth_runtime_context_t *ctx, const char *str, forth_cell_t length)
{
	forth_cell_t i;
	char c;
	int res;
	for (i = 0; i < length; i++)
	{
		c = str[i];
		// Board_Putc(c);
		if (ctx->extra.fields.cli.output_buffer_size <= ctx->extra.fields.cli.output_buffer_ix)
		{
			res = forth_cli_flush_output(ctx);

			if (0 > res)
			{
				return res;
			}
		}

		ctx->extra.fields.cli.output_buffer[ctx->extra.fields.cli.output_buffer_ix++] = c;
	}
	return 0;
}

static int forth_cli_send_cr(forth_runtime_context_t *ctx)
{
	ctx->extra.fields.script.output_buffer[ctx->extra.fields.script.output_buffer_ix++] = '\r';
	ctx->extra.fields.script.output_buffer[ctx->extra.fields.script.output_buffer_ix++] = '\n';
	return forth_cli_flush_output(ctx);
}
#endif
static int forth_run_input_cmd_console(forth_runtime_context_t *ctx)
{
	char *cmd = "quit";
	int res;
	ctx->extra.fields.cli.input_consumed = 0;
	// ----------------------------------------------------------
	ctx->extra.fields.cli.output_buffer = output_buffer;
	ctx->extra.fields.cli.output_buffer_size = (CLI_OUTPUT_BUFFER_SIZE) - 2;
	ctx->extra.fields.cli.output_buffer_ix = 0;
	// ----------------------------------------------------------

	ctx->write_string = &forth_cli_write_str;
	ctx->send_cr = forth_cli_send_cr;
	res = (int)Forth(ctx, cmd, strlen(cmd), 0);
	forth_cli_flush_output(ctx);
	// PRINTF("Forth() = %d\r\n", res);
	return res;
}
// ------------------------------------------------------------------------------------------------------
int forth_cli_init(void)
{
	int res;
	struct forth_runtime_context *ctx = &cli_context;
	forth_context_init_data_t init_data = { 0 };

    memset(ctx, 0, sizeof(struct forth_runtime_context));

    init_data.dictionary = (forth_dictionary_t *)forth_os_dictionary;
    init_data.data_stack = cli_data_stack;
    init_data.data_stack_cell_count = CLI_DS_SIZE;
    init_data.return_stack = cli_return_stack;
    init_data.return_stack_cell_count = CLI_RS_SIZE;
    init_data.search_order = search_order;
    init_data.search_order_slots = FORTH_SEARCH_ORDER_SIZE;

    // Some of these have overlapping functionality, perhaps simply later.....
	res = Forth_InitContext(ctx, &init_data);

    if (0 != res)
    {
    	PRINTF("forth_InitContext() has returned %d\r\n", res);
    	return res;
    }

//    forth_cli_reset_context(ctx);

   	ctx->terminal_width = 80;
   	ctx->terminal_height = 25;
   	ctx->write_string = &forth_cli_write_str;
//   	ctx->page = &page;
//   	ctx->at_xy = &at_xy;
   	ctx->send_cr = &forth_cli_send_cr;
    ctx->accept_string = &forth_cli_accept_str;
//   	ctx->key = &key;
//   	ctx->key_q = &key_q;
//   	ctx->ekey = &ekey;
//   	ctx->ekey_q = &ekey_q;
//   	ctx->ekey_to_char = &ekey_to_char;
   	//ctx->sd = -1;
   	//ctx->latest_key = -1;

#if defined(FORTH_INCLUDE_BLOCKS)
	ctx->block_buffers = &forth_BLK_buffers;
#endif
	return 0;
}
// ------------------------------------------------------------------------------------------------------
void cli_loop(void *p)
{
	while (1)
	{
		OS_SYS_GETSEMAPHORE(semCli, OS_SYS_TIMEOUT_FOREVER); // Wait for something to do.

		if (PACKET_TYPE_COMMAND_CLI == cli_cmd)
		{
			forth_run_input_cmd(&cli_context);
		}
		else
		{
			forth_run_input_cmd_console(&cli_context);
		}

		cli_context.extra.caller_context = 0;
		OS_SYS_POSTSEMAPHORE(cliBufferLock); // Release the buffer.
	}
}

int packetized_Processheader_Command(PacketizedProtoHandler_t *pph, const PacketHeader_t *h, uint16_t extended_type, uint8_t **buffer)
{
	int res;
	switch(extended_type)
	{
		case (PACKET_TYPE_COMMAND_CLI):
		case (PACKET_TYPE_COMMAND_CLI_CONSOLE):
				if (h->payloadLength >= (FORTH_TIB_SIZE)) // Leave one byte at the end for '\0'.
				{
					// Packet payload would not fit into the buffer.
					// Return an error.
					return PACKET_HEADER_PROCESS_ERROR;
				}
				// The assumption here is that there are multiple channels open for communication, but we only have one buffer for CLI.
				// So lock the buffer when we use it.
				// This obviously would not work if the header is processed in an ISR.
				// If there are indeed multiple channels that requires rapid processing of incoming headers
				// and each can call the command line perhaps add a buffer to PacketizedProtoHandler_t.
				// It uses more memory though, so it depends on what you are implementing if it is worth it.
				// As a simple example using only one buffer from task level code this one will do.

				// Board_Puts("Header: PACKET_TYPE_COMMAND_CLI\r\n");
#if 0
				OS_SYS_GETSEMAPHORE(cliBufferLock, OS_SYS_TIMEOUT_FOREVER); // Lock the buffer and other variables.
#else
				res = OS_SYS_GETSEMAPHORE(cliBufferLock, OS_SYS_MS_TO_TICKS(15000)); // Lock the buffer and other variables.
				if (0 != res)
				{
					return PACKET_HEADER_PROCESS_ERROR;
				}
#endif
				cli_context.tib_count = h->payloadLength;
				*buffer = (uint8_t *)cli_context.tib;
				return PACKET_HEADER_PROCESS_PENDING;

			case PACKET_TYPE_COMMAND_CLI_SCRIPT_TEXT:
				if (sizeof(uploaded_script_buffer) >= h->payloadLength)
				{
					*buffer = uploaded_script_buffer;
					uploaded_script_length = 0;
				}
				return PACKET_HEADER_PROCESS_PENDING;

			default:
				PUTS("Unknown command type sent to CLI (header).\r\n");
				break;

	}

	return PACKET_HEADER_PROCESS_UNKNOWN;	// Packet wasn't processed, it is not recognized.
}

int packetized_ProcessPayload_Command(PacketizedProtoHandler_t *pph, const PacketHeader_t *h, uint16_t extended_type, const uint8_t *buffer)
{
	//PRINTF("%s() extended_type = %u\r\n", __FUNCTION__, extended_type);

	switch(extended_type)
	{
		case (PACKET_TYPE_COMMAND_CLI):
			cli_cmd = PACKET_TYPE_COMMAND_CLI;
			cli_context.extra.selector = FORTH_FEATURE_SELECTOR_PACKETIZED_CLI;
			cli_context.extra.caller_context = pph;
			//forth_run_input_cmd(&cli_context);
			//OS_SYS_POSTSEMAPHORE(cliBufferLock);
			OS_SYS_POSTSEMAPHORE(semCli); // Signal the command interpreter task that there is something to do.
			return PACKET_PAYLOAD_PROCESS_FINISHED;

		case (PACKET_TYPE_COMMAND_CLI_CONSOLE):
			cli_cmd = PACKET_TYPE_COMMAND_CLI_CONSOLE;
			cli_context.extra.selector = FORTH_FEATURE_SELECTOR_PACKETIZED_CLI;
			cli_context.extra.caller_context = pph;
			// cli_buffer[cli_len] = '\0'; // Append a zero byte, this is just a temporary hack.
			OS_SYS_POSTSEMAPHORE(semCli); // Signal the command interpreter task that there is something to do.
		 	// Technically the command is still being processed but it is no longer a concern of the communication protocol.
		 	// So just return that the protocol does not need to do anything.
			// The assumption is that any reply will be send by the command interpreter subsystem.
			return PACKET_PAYLOAD_PROCESS_SUCCESS;

		case PACKET_TYPE_COMMAND_CLI_SCRIPT_TEXT:
			uploaded_script_length = h->payloadLength;
			HexDump(uploaded_script_buffer, uploaded_script_length);
			return PACKET_PAYLOAD_PROCESS_SUCCESS;
			break;

		default:
			PUTS("Unknown command type sent to CLI (payload).\r\n");
			break;
	}

	return PACKET_PAYLOAD_PROCESS_FAILURE;
}

int packetized_CleanupUnprocessed_Command(PacketizedProtoHandler_t *pph, const PacketHeader_t *h, uint16_t extended_type, const uint8_t *buffer)
{
	switch(extended_type)
	{
		case (PACKET_TYPE_COMMAND_CLI):
		case (PACKET_TYPE_COMMAND_CLI_CONSOLE):
			// Release the buffer here.
			OS_SYS_POSTSEMAPHORE(cliBufferLock);
			return 0;
	}
	return 0;
}

void packetized_UserBreak_Command(PacketizedProtoHandler_t *pph)
{
	OS_SYS_DECLARE_CRITICAL_STATE();
	OS_SYS_CRITICAL_ENTER();
		if ((FORTH_FEATURE_SELECTOR_PACKETIZED_CLI == cli_context.extra.selector)  && (pph == cli_context.extra.caller_context))
		{
			cli_context.user_break = 1;
		}
	OS_SYS_CRITICAL_EXIT();
	// PRINTF("%s() selector = %u, user_break = %u (%p, %p)\r\n", __FUNCTION__, (uint32_t)(cli_context.extra.selector), cli_context.user_break, cli_context.extra.caller_context, pph);
}

static int packetized_Cli_Send_Script(PacketizedProtoHandler_t *pph, const uint8_t *script_buffer, uint32_t script_length)
{
	int res;
	PacketHeader_t header;
	packetized_MakeHeader(&header, PACKET_ROUTING_COMMAND|PACKET_INFO_USE_CRC, PACKET_TYPE_COMMAND_CLI_SCRIPT_TEXT, script_length);
	res = packetized_SendPacket(pph, &header, script_buffer);
	return res;
}

int packetized_Handle_Solicit_Command(PacketizedProtoHandler_t *pph, uint8_t type, const uint8_t *buffer, uint32_t length)
{
	if (PACKET_TYPE_COMMAND_CLI_SCRIPT_TEXT == type)
	{
		if (0 > packetized_Cli_Send_Script(pph, uploaded_script_buffer, uploaded_script_length))
		{
			return -1;
		}
		return 0;
	}
	return -1;
}

// UPLOADED-SCRIPT ( -- c-addr length )
void forth_uploaded_script(forth_runtime_context_t *ctx)
{
	forth_PUSH(ctx, (forth_cell_t)uploaded_script_buffer);
	forth_PUSH(ctx, (forth_cell_t)uploaded_script_length);
}

int CliInit(void)
{
	OS_SYS_CREATESEMAPHORE(cliBufferLock, 1);
	OS_SYS_CREATESEMAPHORE(semCli, 0);
	forth_cli_init();
	return 0;
}

#endif
