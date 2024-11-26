/*
* forth_telnet_wrapper.c
*
*  Created on: Dec 2, 2020
*      Author: Andras Zsoter andras.zsoter@aequorix.com
*
* Copyright (c) 2020-2023 Andras Zsoter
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

// This was a telnet demo for the Embeddable Forth Command Interpreter but it
// has been converted to use the Seamless Forth Scripting Engine.
// This is a quick and dirty example how to control the Forth Engine over a telnet connection.
//
// This is a simple, single threaded implementation, it does not process incoming characters until someone is trying to read them.
// As a consequence, CTRL-C/Break type of characters are not detected until we try to read keyboard input.
// So they may not be nearly as useful as one may think.
//

#include <string.h>
#include <alloca.h>
#include <forth_os.h>
#include <os_sys.h>
#include <in.h>
#include <socket.h>
#include <net_utils.h>
#include <api_error.h>
#include <printing.h>
#include <forth.h>
#include <forth_internal.h>
#include <forth_os.h>

#undef DEBUG_TELNET

// https://www.ietf.org/rfc/rfc764.txt

#define TELNET_SE   240
#define TELNET_NOP	241
#define TELNET_DM	242
#define TELNET_BRK	243
#define TELNET_IP	244
#define TELNET_AO	245
#define TELNET_AYT	246
#define TELNET_EC	247
#define TELNET_EL	248
#define TELNET_GA	249

#define TELNET_SB   250 // https://datatracker.ietf.org/doc/html/rfc1184
#define TELNET_WILL 251
#define TELNET_WONT 252
#define TELNET_DO   253
#define TELNET_DONT 254
#define TELNET_IAC  255

// https://datatracker.ietf.org/doc/html/rfc1184

#define TELNET_LINEMODE_MODE 1
#define TELNET_LINEMODE_MASK_EDIT 1

// https://www.iana.org/assignments/telnet-options/telnet-options.xhtml#telnet-options-1
#define TELNET_OPTION_ECHO 1
#define TELNET_OPTION_LINEMODE 34
// -------------------------------------- Characters ----------------------------------------------
#define TELNET_CHARACTER_CTRL_C		 3
#define TELNET_CHARACTER_CTRL_D		 4
#define TELNET_CHARACTER_CTRL_Z		26
#define TELNET_CHARACTER_BACKSPACE	 8
// -------------------------------------- Output --------------------------------------------------
// Write all the bytes in a buffer to a socket.
static forth_scell_t write_all(int sd, const char *buff, size_t len)
{
	int res;
	res = socket_write_blocking(sd, buff, len);
	return res;
}

// Write a string to a socket.
static int write_str(struct forth_runtime_context *rctx, const char *str, forth_cell_t length)
{
	forth_scell_t written;

#if defined(DEBUG_TELNET)
	const char *p = str;
	forth_cell_t len = length;
#endif

	if (0 == length)
	{
		return 0;
	}

#if defined(DEBUG_TELNET)
	while(len--)
	{
		PUTC(*p++);
	}
#endif

	written = write_all(rctx->extra.fields.telnet.sd, str, length);

	if (written <= 0)
	{
		return -1;
	}

	rctx->terminal_col += length;

	return 0;
}

static int page(struct forth_runtime_context *rctx)
{
	forth_scell_t written;

	//return write_all(rctx->extra.fields.telnet.sd, "\014", 1);

	written = write_all(rctx->extra.fields.telnet.sd, "\033c", 2);

	if (written <= 0)
	{
		return -1;
	}

	rctx->terminal_col = 0;
	return 0;
}

static int send_cr(struct forth_runtime_context *rctx)
{
	forth_scell_t written;

	written = write_all(rctx->extra.fields.telnet.sd, "\r\n", 2);

	if (written <= 0)
	{
		// PUTS("send_cr() has failed\r\n");
		return -1;
	}

	rctx->terminal_col = 0;
	return 0;
}

static void emit(struct forth_runtime_context *rctx, char c)
{
	rctx->write_string(rctx, &c, 1);
}

static char *format_num(unsigned int num, char *p)
{
	do
	{
		*--p = '0' + (num % 10);
		num = num / 10;
	} while (0 != num);

	return p;
}

static int at_xy(struct forth_runtime_context *rctx, forth_cell_t x, forth_cell_t y)
{
	forth_scell_t written;

	char buff[10];
	char *p;
	emit(rctx, 27);								// ESC
	emit(rctx, '[');							// [
	p = format_num(y + 1, buff + 10);
	write_all(rctx->extra.fields.telnet.sd, p, (buff + 10) - p);	// column
	emit(rctx,';');								// ;
	p = format_num(x + 1, buff + 10);
	written = write_all(rctx->extra.fields.telnet.sd, p, (buff + 10) - p);	// row
	emit(rctx, 'H');							// H
	rctx->terminal_col = y;

	if (written <= 0)
	{
		return -1;
	}

	return 0;
}
// --------------------------------------- Input --------------------------------------------------
static forth_scell_t get_next_byte(struct forth_runtime_context *rctx, int wait)
{
	char c;
	int ret = -1;

	while (ret < 0)
	{
		if (0 == wait)
		{
#if defined(DEBUG_TELNET)
			PUTS("socket_read()\r\n");
#endif
			ret = socket_read_nonblocking(rctx->extra.fields.telnet.sd, &c, 1);
		}
		else
		{
#if defined(DEBUG_TELNET)
			PUTS("socket_read_blocking()\r\n");
#endif
			ret = socket_read_blocking(rctx->extra.fields.telnet.sd, &c, 1);
		}

		if (0 == ret)
		{
#if defined(DEBUG_TELNET)
			PRINTF("get_next_byte(%d): ret = %d\r\n", rctx->sd, ret);
#endif
			//return 0;
			return -1;
		}

		if (0 > ret)
		{

#if defined(DEBUG_TELNET)
			PRINTF("get_next_byte(%d): ret = %d error=%d\r\n", rctx->sd, ret, error);
#endif
			if (API_EAGAIN == ret)
			{
				if (0 == wait)
				{
					return 0;
				}
				OS_SYS_DELAY(1);
				continue;
			}
			return -1;
		}
	}


	// PRINTF("%s c= %3u\r\n",__FUNCTION__,c);

	return (forth_scell_t)c;
}

//
// Implementing proper telnet negotiation is beyond the scope of this simple example, just throw away telnet stuff.
// Return values:
// -1 Failed to get character
// 1: -- Not sure what to do with this character....
// 0: Processed
//
int telnet_stuff(struct forth_runtime_context *rctx)
{
	char o_buff[4];
	forth_cell_t k;

	k = get_next_byte(rctx, 1);

	if ((forth_cell_t)-1 == k)
	{
		return -1;
	}

#if defined(DEBUG_TELNET)
	PRINTF("-K = %08x\r\n", k);
#endif

	if (k < 128)
	{
		return 1; // ??
	}

	switch(k)
	{
		case TELNET_IAC: // Escaped IAC
				rctx->extra.fields.telnet.latest_key = TELNET_IAC;
			return 0;

		case TELNET_SB:
			do
			{
					do {
						k = get_next_byte(rctx, 1);

						if ((forth_cell_t)-1 == k)
						{
							return -1;
						}

#if defined(DEBUG_TELNET)
						PRINTF("-K = %08x\r\n", k);
#endif

					} while (TELNET_IAC != k);
					k = get_next_byte(rctx, 1);

					if ((forth_cell_t)-1 == k)
					{
						return -1;
					}
#if defined(DEBUG_TELNET)
					PRINTF("-K = %08x\r\n", k);
#endif
			} while(TELNET_SE != k);
			return 0;

		case TELNET_IP: // Interrupt process.
			PUTS("Interrupt Process\r\n");
			rctx->user_break = 1;
			return 0;

		case TELNET_BRK:
			PUTS("BREAK\r\n");
			rctx->user_break = 1;
			return 0;

		case TELNET_WILL:
			k = get_next_byte(rctx, 1);

			if ((forth_cell_t)-1 == k)
			{
				return -1;
			}
#if defined(DEBUG_TELNET)
			PRINTF("WILL -K = %08x\r\n", k);
#endif
			return 0;

		case TELNET_WONT:
			k = get_next_byte(rctx, 1);

			if ((forth_cell_t)-1 == k)
			{
				return -1;
			}
#if defined(DEBUG_TELNET)
			PRINTF("WONT -K = %08x\r\n", k);
#endif
			return 0;

		case TELNET_DO:
			k = get_next_byte(rctx, 1);

			if ((forth_cell_t)-1 == k)
			{
				return -1;
			}
#if defined(DEBUG_TELNET)
			PRINTF("DO -K = %08x\r\n", k);
#endif
			if (6 == k) // The other side wants us to do something (send timing marks?)
			{
				o_buff[0] = TELNET_IAC;
				o_buff[1] = TELNET_WONT;
				o_buff[2] = 6;
				if (0 >= write_all(rctx->extra.fields.telnet.sd, o_buff, 3)) // But we won't do that.
				{
					return -1;
				}
			}
			return 0;

		case TELNET_DONT:
			k = get_next_byte(rctx, 1);

			if ((forth_cell_t)-1 == k)
			{
				return -1;
			}
#if defined(DEBUG_TELNET)
			PRINTF("DONT -K = %08x\r\n", k);
#endif
			return 0;
	}

	return 0;
}

// Try to get a valid character from the socket.
// If there is some telnet related traffic try to get rid of it.
// Return values:
// -1: Error
//  0: Nothing has happened.
//  1: There is a valid character in rctx->latest_key.
static forth_scell_t try_refill_char(struct forth_runtime_context *rctx, int wait)
{
	forth_scell_t ret;

	if (0 < rctx->extra.fields.telnet.latest_key)
	{
		return 1; // Already a valid char;
	}

	ret = get_next_byte(rctx, wait);

#if defined(DEBUG_TELNET)
	if (TELNET_IAC == ret)
	{
		PUTS("Telnet got: IAC\r\n");
	}
#endif

	if (0 > ret)	// Error.
	{
		return -1;
	}

	if (0 == ret)
	{
		return 0;
	}

	if (TELNET_IAC == ret)
	{
		if (0 < telnet_stuff(rctx))	// This could technically block, but we ignore it for KEY and EKEY?
		{
			return -1;
		}
		return 0;
	}

	rctx->extra.fields.telnet.latest_key = ret;
	return 1;
}

static forth_scell_t get_next_char(struct forth_runtime_context *rctx)
{
	forth_scell_t ret;

	while (0 > rctx->extra.fields.telnet.latest_key)
	{
		if (0 > try_refill_char(rctx, 1))
		{
			return -1;
		}
	}

	ret = rctx->extra.fields.telnet.latest_key;
	rctx->extra.fields.telnet.latest_key = -1;
	return ret;
}
// ------------------------------------ Forth Stuff -----------------------------------------------
// These are fake, in reality they should be more complicated to follow the rules in the FORTH standard.
// KEY
static forth_cell_t key(struct forth_runtime_context *rctx)
{
	forth_scell_t c = get_next_char(rctx);

	if (TELNET_CHARACTER_CTRL_C == c)
	{
		PUTS("Control-C\r\n");
		rctx->user_break = 1;
	}

    if (127 == c || 8 == c || 7 == c)       // Ugly, but I have no idea what the proper symbolic names are.
    {
            c = TELNET_CHARACTER_BACKSPACE;
    }

	return (forth_cell_t)c;
}

// EKEY?
static forth_cell_t ekey_q(struct forth_runtime_context *rctx)
{
	if (0 > try_refill_char(rctx, 0))
	{
		return -1;
	}

	if (0 < rctx->extra.fields.telnet.latest_key)
	{
		return 1;
	}

	return FORTH_FALSE;
}

// KEY?
static forth_cell_t key_q(struct forth_runtime_context *rctx)
{
	return rctx->ekey_q(rctx);
}

// EKEY
static forth_cell_t ekey(struct forth_runtime_context *rctx)
{
	forth_cell_t c = rctx->key(rctx);

	if ((forth_cell_t)-1 == c)
	{
		return c;
	}

	return ((forth_cell_t)c) << 8;
}

// EKEY>CHAR
static forth_cell_t ekey_to_char(struct forth_runtime_context *rctx, forth_cell_t ek)
{
	return 0xFF & (ek >> 8);
}

static forth_scell_t accept_str(struct forth_runtime_context *rctx, char *buffer, forth_cell_t length)
{
	char *p = buffer;
	forth_cell_t k;
	char c;

	for (k = rctx->key(rctx); ('\n' != k) && ('\r' != k) && ((p - buffer) < length); k = rctx->key(rctx))
	{
#if defined(DEBUG_TELNET)
		PRINTF("c = %08x\r\n", k);
#endif
		if ((forth_cell_t)-1 == k)
		{
			return -1;
		}

		c = (char)k;

		switch(c)
		{
			case 0:
				break;

			case TELNET_CHARACTER_CTRL_C: // Break
				return 0;

			case TELNET_CHARACTER_CTRL_D: // EOF -- Close connection
				return -1;

			case TELNET_CHARACTER_BACKSPACE:
				emit(rctx, 0x08);
				emit(rctx, ' ');
				emit(rctx, 0x08);

				if (p > buffer)
				{
					p--;
				}
				break;

			case TELNET_CHARACTER_CTRL_Z: // Also do an EOF -- Close connection
				return -1;

			default:
			    emit(rctx, c);
			    *p++ = c;
				break;
		}
	}

	emit(rctx, FORTH_CHAR_SPACE);

#if defined(DEBUG_TELNET)
	//forth_dump(rctx, buffer, p - buffer);
	HEXDUMP(buffer, p - buffer);
#endif

	return p - buffer;
}

#if 1
static const char will_echo[] = { TELNET_IAC, TELNET_WILL, TELNET_OPTION_ECHO };
static const char line_mode_neg[] = { TELNET_IAC, TELNET_DONT, TELNET_OPTION_LINEMODE };
static const char line_mode[] = { TELNET_IAC, TELNET_SB, TELNET_OPTION_LINEMODE, TELNET_LINEMODE_MODE, 0, TELNET_IAC, TELNET_SE };
#endif
int forth_run_forth_network(int sd, unsigned int dstack_cells, unsigned int rstack_cells)
{
	int res;
	const char *cmd;
	struct forth_runtime_context *rctx;
	forth_cell_t *sp;
	forth_cell_t *rp;
	forth_cell_t *search_order;
	forth_context_init_data_t init_data = { 0 };
	forth_cell_t size = sizeof(struct forth_runtime_context) + sizeof(forth_cell_t) * (dstack_cells + rstack_cells + (SEARCH_ORDER_SIZE));
#if 1
	socket_write_blocking(sd, will_echo, sizeof(will_echo));
	socket_write_blocking(sd, line_mode_neg, sizeof(line_mode_neg));
	socket_write_blocking(sd, line_mode, sizeof(line_mode));
#endif

    char *ctx = alloca(size);
    if (0 == ctx)
    {
    	PRINTF("ERROR: Failed to create Forth runtime context!\r\n");
    	return -1;
    }

    memset(ctx, 0, size);

    rctx = (struct forth_runtime_context *)ctx;
    sp = (forth_cell_t *)(rctx + 1);
    rp = sp + dstack_cells;
    search_order = rp + rstack_cells;

	init_data.dictionary = (forth_dictionary_t *)forth_os_dictionary;
	init_data.data_stack = sp;
	init_data.data_stack_cell_count = dstack_cells;
	init_data.return_stack = rp;
	init_data.return_stack_cell_count = rstack_cells;
	init_data.search_order = search_order;
	init_data.search_order_slots = SEARCH_ORDER_SIZE;

    res =Forth_InitContext(rctx, &init_data);

    if (0 != res)
    {
    	PRINTF("forth_InitContext() has returned %d\r\n", res);
    	return res;
    }


   	rctx->terminal_width = 80;
   	rctx->terminal_height = 25;
   	rctx->write_string = &write_str;
   	rctx->page = &page;
   	rctx->at_xy = &at_xy;
   	rctx->send_cr = &send_cr;
    rctx->accept_string = &accept_str;
   	rctx->key = &key;
   	rctx->key_q = &key_q;
   	rctx->ekey = &ekey;
   	rctx->ekey_q = &ekey_q;
   	rctx->ekey_to_char = &ekey_to_char;
   	rctx->extra.fields.telnet.sd = sd;
   	rctx->extra.fields.telnet.latest_key = -1;

	rctx->extra.selector = FORTH_FEATURE_SELECTOR_TELNET;
	rctx->extra.caller_context = 0;

	cmd = ".sys quit";
    return Forth(rctx, cmd, strlen(cmd), 1);
}
// ------------------------------------------------------------------------------------------------
static void tweak_keepalive(int sd, int idle, int interval, int count)
{
	int res;
	int tmp;
	tmp = 1;
	socklen_t ol = sizeof(int);
	res = getsockopt(sd, SOL_SOCKET, SO_KEEPALIVE, &tmp, &ol);
#if defined(DEBUG_TELNET)
	PRINTF("getsockopt(sd, SOL_SOCKET, SO_KEEPALIVE,..) = %d, val = %d\r\n", res, tmp);
#endif

	tmp = 1;
	res = setsockopt(sd, SOL_SOCKET, SO_KEEPALIVE, &tmp, sizeof(int));
#if defined(DEBUG_TELNET)
	PRINTF("setsockopt(sd, SOL_SOCKET, SO_KEEPALIVE,..) = %d\r\n", res);
#endif

	tmp = idle;
	res = setsockopt(sd, IPPROTO_TCP, TCP_KEEPIDLE, &tmp, sizeof(int));
#if defined(DEBUG_TELNET)
	PRINTF("setsockopt(sd, IPPROTO_TCP, TCP_KEEPIDLE, %d, ..) = %d\r\n", tmp, res);
#endif

	tmp = interval;
	res = setsockopt(sd, IPPROTO_TCP, TCP_KEEPINTVL, &tmp, sizeof(int));
#if defined(DEBUG_TELNET)
	PRINTF("setsockopt(sd, IPPROTO_TCP, TCP_KEEPINTVL, %d, ..) = %d\r\n", tmp, res);
#endif

	tmp = count;
	res = setsockopt(sd, IPPROTO_TCP, TCP_KEEPCNT, &tmp, sizeof(int));
#if defined(DEBUG_TELNET)
	PRINTF("setsockopt(sd, IPPROTO_TCP, TCP_KEEPCNT, %d, ..) = %d\r\n", tmp, res);
#else
	(void)res; // To pacify compilers.
#endif
}

// Recycle the socket as soon as it is closed.
static void dont_linger(int sd)
{
	int res;
	struct linger l;
	l.l_onoff = 1;
	l.l_linger = 0;
	res = setsockopt(sd, SOL_SOCKET, SO_LINGER, &l, sizeof(l));
#if defined(DEBUG_TELNET)
	PRINTF("setsockopt(sd, SOL_SOCKET, SO_LINGER, {%d, %d}, ..) = %d\r\n", l.l_onoff, l.l_linger, res);
#else
	(void)res; // To pacify compilers.
#endif
}
// ------------------------------------------------------------------------------------------------
// Telnet server thread.
void forth_telnet_server(void *p)
{
	struct sockaddr_in address;
	socklen_t addrlen = sizeof(address);
	int res, s, sc;

	s = tcp_server_socket(TELNET_SERVER_PORT, 1);

	if (0 > s)
	{
		PUTS("forth_telnet_server(): Failed to create server socket\r\n");
		return;
	}

	dont_linger(s);
	tweak_keepalive(s, 30, 15, 4);

	while (1)
	{
		sc = socket_accept(s, (struct sockaddr *)&address, &addrlen, 0);

		if (0 > sc)
		{
			PRINTF("ERROR: socket_accept() returned=%d\r\n", sc);
			continue;
		}
		else
		{
			PRINTF("Accepted socket = %u\r\n", sc);
		}

		dont_linger(sc);
		//tweak_keepalive(sc);
		tweak_keepalive(sc, 600, 60, 8);


		forth_run_forth_network(sc, 128, 128);

		res = socket_close(sc);
		PRINTF("socket_close() has returned = %d\r\n", res);
	}
}
