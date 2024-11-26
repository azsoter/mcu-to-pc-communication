/*
* sp_httpd.c
*
*  Created on: Jan 18, 2021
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

// This is a HTTP server that is a bit like a 'science project' experiment, but it should be usable.
// Single threaded, so some parts may look weird as they try to read what is coming out of a socket and process it or write
// what can be buffered and then move on, so that other open sockets can be serviced.

#include <ctype.h>
#include <sp_httpd.h>
#include <printing.h>
#include <in.h>
#include <socket.h>
#include <socket_select.h>
#include <net_utils.h>
#include <string.h>
#include <api_error.h>
#include <debug_reg.h>
#include <forth_scripting.h>

#define HTTPD_VERBOSE_EVICTIONS 1
// #define HTTPD_VERBOSE_INPUT_PROCESSING
#define HTTPD_VERBOSE_SELECT 1
#define HTTPD_VERBOSE_ACCEPT 1

// #define HTTPD_DEBUG_INPUT_PROCESSING
// #define HTTPD_DEBUG_LOOP 1
// #define HTTPD_DEBUG_DAEMON_OUTPUT 1
// #define HTTPD_DEBUG_SOCKOPTS 1

// #define HTTPD_DEBUG_SCRIPT 1

const char *response_200 = "HTTP/1.1 200 OK";
const char *response_404 = "HTTP/1.1 404 Not Found";
const char *response_500 = "HTTP/1.1 500 Internal Server Error";
const char *response_501 = "HTTP/1.1 501 Not implemented";

const char *text_html ="text/html";
const char *text_plain = "text/plain";
const char *text_css = "text/css";
const char *image_gif = "image/gif";
const char *image_jpeg = "image/jpeg";
const char *image_png = "image/png";
const char *application_javascript = "application/javascript";

#if defined(HTTPD_DEBUG_INPUT_PROCESSING)
void httpd_dbng_print_input(httpd_state_t *httpd)
{
	int i;
	PUTS("Input:");
	for (i = 0; i < httpd->input_chars; i++)
	{
		PUTC(httpd->input[i]);
	}
	PUTC('\r');
	PUTC('\n');
}
#endif
void httpd_set_internal_timestamp(httpd_state_t *httpd);
// ---------------------------------------------------------------------------------------

//
// Check if the end of a string is equal to a certain other sting.
// Useful for e.g. looking for file name extensions.
//
int string_end_equal(const char *str, const char *end_to_match)
{
	size_t len = strlen(str);
	size_t elen = strlen(end_to_match);

    if(len >= elen)
    {
        if(!strcmp(str + len - elen, end_to_match))
        {
            return 1;
        }
    }
    return 0;
}

//
// Get the file mime type. based on file name extension.
// It defaults to text/html if the type is not recognized.
//
const char *http_content_type_name(const char *filename)
{
	if (string_end_equal(filename, ".html") || string_end_equal(filename, ".htm"))
	{
		return text_html;
	}

	if (string_end_equal(filename, ".txt"))
	{
		return text_plain;
	}

	if (string_end_equal(filename, ".css"))
	{
		return text_css;
	}

	if (string_end_equal(filename, ".jpg") || string_end_equal(filename, ".jpeg"))
	{
		return image_jpeg;
	}

	if (string_end_equal(filename, ".png"))
	{
		return image_png;
	}

	if (string_end_equal(filename, ".gif"))
	{
		return image_gif;
	}

	if (string_end_equal(filename, ".js"))
	{
		return application_javascript;
	}

	return text_html;
}


void httpd_set_content_type_html(httpd_state_t *httpd)
{
	httpd->response_content_type = text_html;
}

void httpd_set_content_type_plaintext(httpd_state_t *httpd)
{
	httpd->response_content_type = text_plain;
}
// ---------------------------------------------------------------------------------------
void httpd_consume_input(httpd_state_t *httpd, unsigned int len)
{
	if (0 == len)
	{
		return;
	}

	if (len < httpd->input_chars)
	{
		memmove(httpd->input, httpd->input + len, httpd->input_chars - len);
		httpd->input_chars -= len;
	}
	else
	{
		httpd->input_chars = 0;
	}
}

int httpd_check_verb(httpd_state_t *httpd)
{
	if ((4 <= httpd->input_chars) && (0 == strncasecmp(httpd->input, "GET ", 4)))
	{
		httpd->verb = httpd_verb_get;
		httpd_consume_input(httpd, 4);
		return 0;
	}

	if ((5 <= httpd->input_chars) && (0 == strncasecmp(httpd->input, "HEAD ", 5)))
	{
		httpd->verb = httpd_verb_head;
		httpd_consume_input(httpd, 5);
		return 0;
	}

	if ((5 <= httpd->input_chars) && (0 == strncasecmp(httpd->input, "POST ", 5)))
	{
		httpd->verb = httpd_verb_post;
		httpd_consume_input(httpd, 5);
		return 0;
	}

	return -1;
}

int httpd_check_path(httpd_state_t *httpd)
{
	unsigned int i;
	for (i = 0; (i < httpd->input_chars) && (HTTPD_SPACE == httpd->input[i]);) i++;
	httpd_consume_input(httpd, i);
	if (1 <= httpd->input_chars)
	{
		for (i=0; (i < httpd->input_chars) && (HTTPD_SPACE != httpd->input[i]);) i++;
		if ((i < httpd->input_chars) && (0 < i))
		{
			if (i < (HTTPD_SUPPORTED_PATH_LENGTH))
			{
				memcpy(httpd->path, httpd->input, i);
				httpd->path[i] = 0;
				httpd_consume_input(httpd, i);
				httpd->path_defined = 1;
				return 0;
			}
			else
			{
				httpd->input_overrun = 1;
				return -1;
			}
		}
	}
	return -1;
}

int httpd_check_end(httpd_state_t *httpd, char c)
{
	httpd->last_4_chars = 	(httpd->last_4_chars << 8) | (uint8_t)c;
	if (0x0d0a == (0xFFFF & httpd->last_4_chars))
	{
		httpd->eol = 1;
		httpd->input_chars = 0;
		httpd->input_overrun = 0;
		if ((httpd_verb_undefined != httpd->verb) && httpd->path_defined)
		{
			httpd->start_line_done = 1;
		}
	}

	if (0x0d0a0d0a == httpd->last_4_chars)
	{
		httpd->request_done  = 1;
		return 1;
	}

	return 0;
}

const char *content_length = "Content-Length:";
int httpd_process_char(httpd_state_t *httpd, char c)
{
	size_t len;
	char *p;

#if defined(HTTPD_DEBUG_INPUT_PROCESSING)
	httpd_dbng_print_input(httpd);
	PUTC(c);
#endif

#if defined(HTTPD_VERBOSE_INPUT_PROCESSING)
    PUTC(c);
#endif

	if (!httpd->input_overrun)
	{
		// Buffer the input char.
		if (httpd->input_chars < (HTTPD_INPUT_BUFFER_SIZE))
		{
			httpd->input[httpd->input_chars++] = c;
			if (!httpd->start_line_done)
			{
				if (httpd_verb_undefined == httpd->verb)
				{
					httpd_check_verb(httpd);
					return httpd_check_end(httpd, c);
				}

				if (!httpd->path_defined)
				{
					httpd_check_path(httpd);
					return httpd_check_end(httpd, c);
				}
			}
		}
		else
		{
			httpd->input_overrun = 1;
		}
	}

	if ((!httpd->input_overrun) && ('\r' == c))
	{
		len = strlen(content_length);
		if ( (httpd->input_chars > len) && (0 == strncasecmp(httpd->input, content_length, len)))
		{
			p = &(httpd->input[len + 1]);
			httpd->content_length = 0;
			while('\r' != *p)
			{
				if (isdigit((int)(*p)))
				{
					httpd->content_length = (10 * httpd->content_length) + *p - '0'; // ASCII
				}
				p++;
			}
			httpd_consume_input(httpd, p - httpd->input);
#if defined(HTTPD_DEBUG_INPUT_PROCESSING)
			PRINTF("%s Content-Length: %u\r\n", __FUNCTION__, httpd->content_length);
#endif
		}
	}

	return httpd_check_end(httpd, c);
}

void httpd_set_response(httpd_state_t *httpd, const char *fixed_header, const char *content_type, const char*response, size_t response_length)
{
	int header_length;

	httpd->response_index = 0;
	httpd->response_header_index =0;

	if ((0 == response_length) && (0 != response))
	{
		response_length = strlen(response);
	}
	httpd->response = response;
	httpd->response_length = response_length;
#if 1
	header_length = SNPRINTF(httpd->output_header_buffer, HTTPD_OUTPUT_HEADER_BUFFER_SIZE,
			 	 	 	 	 "%s\r\nConnection: close\r\nContent-type: %s\r\nContent-Length: %u\r\nCache-Control: max-age=%u\r\n\r\n",
							 fixed_header, content_type, response_length, httpd->max_age);
#else
	header_length = SNPRINTF(httpd->output_header_buffer, HTTPD_OUTPUT_HEADER_BUFFER_SIZE,
			 	 	 	 	 "%s\r\nConnection: close\r\nContent-type: %s\r\n\r\n",
							 fixed_header, content_type);
#endif
	if (header_length >= HTTPD_OUTPUT_HEADER_BUFFER_SIZE)
	{
		PRINTF("HTTPD: Something is wrong: header_length = %u\r\n", header_length);
	}
	httpd->response_header_length = header_length;
}

void httpd_set404(httpd_state_t *httpd)
{
	httpd_set_response(httpd, response_404, text_html,
		"<html><body><h1>404 File not found</h1><p>The file you are looking for is not on this server.</p></body></html>", 0);
}

void httpd_set500(httpd_state_t *httpd)
{
	httpd_set_response(httpd, response_500, text_html,
		"<html><body><h1>500 Internal Server Error</h1><p>Server cannot perform the requested operation.</p></body></html>", 0);
}

// -------------------------------------------------------------------------
void httpd_report_script_error(httpd_state_t *httpd, struct forth_runtime_context *ctx, int exception_code)
{
	int res;
	unsigned int output_length = HTTPD_DYNAMIC_OUTPUT_BUFFER_SIZE;
	unsigned int len = 0;

	httpd->output[0] = 0;
	strcat(httpd->output,
			"<html><head></head><body><h1>500 Internal Server Error</h1>\r\n"
			"<p>Server cannot perform the requested operation.</p>\r\n<p>");
	len = strlen(httpd->output);
	output_length -= len;

	res = forth_get_script_error_message(ctx, exception_code, httpd->output + len, &output_length);

	if (0 == res)
	{
		len += output_length;
	}
	httpd->output[len] = 0;
	strcat(httpd->output, "</p>\r\n</body>\r\n</html>\r\n");

	httpd_set_response(httpd, response_500, text_html, httpd->output, 0);
}

int httpd_run_script(httpd_state_t *httpd, const web_file_header_t *f)
{
	int res;
	const char *content_type;
	unsigned int output_length = HTTPD_DYNAMIC_OUTPUT_BUFFER_SIZE;
	struct forth_runtime_context *ctx = forth_scripting_get_context_by_index(FORTH_SCRIPT_CONTEXT_INDEX_HTTPD);

	if (0 == ctx)
	{
		return -1;
	}

	forth_scripting_reset_context(ctx);
	forth_scripting_select_httpd(ctx, httpd);
	httpd->script = f;

	res = forth_run_script(ctx, httpd_web_file_content(f), f->length, httpd->output, &output_length);
	if (0 > res)
	{
		httpd_report_script_error(httpd, ctx, res);
		return -1;
	}

	content_type = httpd->response_content_type;

	if (0 == content_type)
	{
		content_type = text_plain;
	}

#if defined(HTTPD_DEBUG_SCRIPT)
	PRINTF("\r\nScript Content-Type: %s, Content-Length: %u\r\n", content_type, output_length);
#endif

	httpd_set_response(httpd, response_200, content_type, httpd->output, output_length);

    return 0;
}
// -------------------------------------------------------------------------
#if 0
static void check_item(httpd_state_t *httpd, const char *item)
{
	char *p;
	size_t len = strlen(item);
	HEXDUMP(item, len);
	HEXDUMP(httpd->input, httpd->input_chars);
	if (0 == strncmp(httpd->input, item, len))
	{
		//PUTS(" EQ\r\n");
		strcat(httpd->output,"<p>");
		strcat(httpd->output, item);
		strcat(httpd->output," = ");
		p = &(httpd->input[len]);
		p+=1;
		while (((p - httpd->input) < httpd->input_chars) && ('&' != *p))
		{
			strncat(httpd->output, p , 1);
			p++;
		}
		strcat(httpd->output,"<p>");
		if ('&' == *p)
		{
			p++;
		}
		httpd_consume_input(httpd, (p - httpd->input));
	}
}
#endif
static int httpd_list_form_items(httpd_state_t *httpd)
{
	unsigned int i;
	HEXDUMP(httpd->input, httpd->input_chars);
	httpd->output[0] = 0;
	strcat(httpd->output, "<html>\r\n<head>\r\n<title>Post Response</title>\r\n</head>\r\n<body>\r\n");
	strcat(httpd->output, "<h1>Form processing output</h1>\r\n");
	for (i = 0; i < httpd->form_item_count; i++)
	{
		if ((0 != httpd->form_items[i].name) && (0 != httpd->form_items[i].value))
		{
			strcat(httpd->output, "<p>");
			strcat(httpd->output, httpd->form_items[i].name);
			strcat(httpd->output, " = ");
			strcat(httpd->output, httpd->form_items[i].value);
			strcat(httpd->output, "</p>");
		}
	}
	strcat(httpd->output,"\r\n</body>\r\n</html>\r\n");
	PUTS(httpd->output);
	httpd_set_response(httpd, response_200, text_html, httpd->output, strlen(httpd->output));
	httpd->outputting = 1;
	return 0;
}

//
// Parameters defined as address and count so as to work with non null-terminated search strings.
//
const char *http_find_form_item(httpd_state_t *httpd, const char *name, unsigned int name_length)
{
	unsigned int i;

	for (i = 0; i < httpd->form_item_count; i++)
	{
		if ((0 != httpd->form_items[i].name) && (0 != httpd->form_items[i].value))
		{
			if ((strlen(httpd->form_items[i].name) == name_length) && (0 == strncmp(httpd->form_items[i].name, name, name_length)))
			{
				return httpd->form_items[i].value;
			}
		}
	}

	return 0;
}

unsigned char httpd_convert_hex_digit(char c) // ASCII
{
	if (isdigit(c))
	{
		return (unsigned char)(c - '0');
	}

	if (isupper(c))
	{
		return (unsigned char)(c - 'A');
	}
	else
	{
		return (unsigned char)(c - 'a');
	}
}

int httpd_post_process_form_input(httpd_state_t *httpd)
{
	int res;

	if (httpd->content_length <= httpd->input_processed)
	{
		if ((HTTP_MAX_FORM_ITEMS) <= ++(httpd->form_item_count))
		{
			return -1;
		}

		PRINTF("%s form_item_count = %u\r\n", __FUNCTION__, httpd->form_item_count);

		if (0 == httpd->script)
		{
			// No processing script, just show what we have parsed.
			return httpd_list_form_items(httpd);
		}
		else
		{
			res = httpd_run_script(httpd, httpd->script);

			if (0 > res)
			{
				// httpd_set500(httpd);
			}

			httpd->outputting = 1;
		}
	}
	return 0;
}

int httpd_process_form_input(httpd_state_t *httpd, char c)
{
	PUTC(c);
	if (0 == httpd->input_processed++)
	{
		httpd->input_chars = 0;
		memset(httpd->input, 0, (HTTPD_INPUT_BUFFER_SIZE));
		httpd->form_item_count = 0;
		httpd->form_items[httpd->form_item_count].name = httpd->input;
	}

	if (httpd->input_chars < (HTTPD_INPUT_BUFFER_SIZE))
	{
		switch(c)
		{
		case '=':
			httpd->input[httpd->input_chars++] = 0;
			httpd->form_items[httpd->form_item_count].value = &(httpd->input[httpd->input_chars]);
			break;

		case '&':
			httpd->input[httpd->input_chars++] = 0;
			httpd->form_item_count++;
			if ((HTTP_MAX_FORM_ITEMS) == httpd->form_item_count)
			{
				return -1;
			}
			httpd->form_items[httpd->form_item_count].name = &(httpd->input[httpd->input_chars]);
			break;

		case '+':
			httpd->input[httpd->input_chars++] = HTTPD_SPACE;
			break;

		case '%':
			httpd->percent_esc_index = 1;
			httpd->percent_escaped_char = 0;
			break;

		default:
			if (0 != httpd->percent_esc_index)
			{
				httpd->percent_escaped_char = 16 * httpd->percent_escaped_char;
				httpd->percent_escaped_char += httpd_convert_hex_digit(c);
				if (3 == ++(httpd->percent_esc_index))
				{
					httpd->percent_esc_index = 0;
					httpd->input[httpd->input_chars++] = httpd->percent_escaped_char;
				}
			}
			else
			{
				httpd->input[httpd->input_chars++] = c;
			}
			break;
		}

	}
// test=example&something=Some+Text

	return httpd_post_process_form_input(httpd);
}
// -------------------------------------------------------------------------
int httpd_set_input_processor(httpd_state_t *httpd)
{
	const web_file_header_t *f;

	if (0 == strcmp("/process_form", httpd->path))
	{
		httpd->process_post = httpd_process_form_input;
		return 0;
	}
#if 0
	if (0 == strncmp("/process_form/", httpd->path, 14))
	{
		f = http_find_file(httpd->path);
		if (0 == f)
		{
			return -1;
		}
		httpd->script = f;
		httpd->process_post = httpd_process_form_input;
		return 0;
	}
#endif
	if (0 == strncmp("/script/", httpd->path, 8))
	{
		f = http_find_file(httpd->path);
		if (0 == f)
		{
			return -1;
		}
		httpd->script = f;
		httpd->process_post = httpd_process_form_input;
		return 0;
	}

	return -1;
}

void http_daemon_input_header(httpd_state_t *httpd)
{
	char c;
	int res = 0;
	const web_file_header_t *f;

	//PUTS("DAEMON INPUT HEADER\r\n");

	while (0 == httpd->request_done)
	{
		res = (int)socket_read_nonblocking(httpd->sd, &c, 1);

		if (API_EAGAIN == res)
		{
			return;
		}

		if (0 >= res)
		{
			PRINTF("%s, res = %d\r\n", __FUNCTION__, res);
			httpd->done = 1;
			return;
		}

		if (0 < res)
		{
			httpd_set_internal_timestamp(httpd);
			res = httpd_process_char(httpd, (char)c);
		}
	}

#if defined(HTTPD_DEBUG_INPUT_PROCESSING)
	PRINTF("verb = %d path = '%s' res = %d\n", httpd->verb, httpd->path, res);
#endif

	switch(httpd->verb)
	{
		case httpd_verb_get:
			f = http_find_file(httpd->path);
			if (0 == f)
			{
				httpd_set404(httpd);
			}
			else
			{
				if (0 == strncmp(f->name, "/script/",8))
				{
					//PUTS("SCRIPT\r\n");
					if (0 > httpd_run_script(httpd, f))
					{
						// httpd_set500(httpd);
					}
				}
				else
				{
					httpd->max_age = 300; // 5 Minutes.
					httpd_set_response(httpd, response_200, http_content_type_name(f->name), httpd_web_file_content(f), f->length);
				}
			}
			httpd->outputting = 1;
			break;

		case httpd_verb_head:
			f = http_find_file(httpd->path);
			if (0 == f)
			{
				httpd_set404(httpd);
			}
			else
			{
				httpd_set_response(httpd, response_200, http_content_type_name(f->name), 0, 0);
			}
			httpd->outputting = 1;
			break;

		case httpd_verb_post:
			httpd->input_chars = 0;
			httpd->input_processed = 0;
			memset(httpd->input, 0, (HTTPD_INPUT_BUFFER_SIZE));
			httpd->form_item_count = 0;
			if (0 > httpd_set_input_processor(httpd))
			{
				httpd_set404(httpd);
				httpd->outputting = 1;
			}
			else
			{
				if (0 == httpd->content_length)
				{
					httpd_post_process_form_input(httpd);
				}
				else
				{
				httpd_set_response(httpd,
					response_200, text_html,
					"<html><body><h1>Almost there</h1><p>Still need to implement a post.</p></body></html>", 0);
				}
			}
			break;

		default:
			httpd_set_response(httpd, response_501, text_html,
					"<html><body><h1>501 Not implemented</h1><p>This server does not implement the requested operation.</p></body></html>", 0);
		break;
	}

}

void http_daemon_input_body(httpd_state_t *httpd)
{
	int res;
	char c;

	//PUTS("DAEMON INPUT BODY\r\n");

	while (1)
	{
		res = (int)socket_read_nonblocking(httpd->sd, &c, 1);

		if (API_EAGAIN == res)
		{
			return;
		}

		if (0 >= res)
		{
			PRINTF("%s, res = %d\r\n", __FUNCTION__, res);
			httpd->done = 1;
			return;
		}

		if (0 < res)
		{
			httpd_set_internal_timestamp(httpd);

			if (0 != httpd->process_post)
			{
				if (0 != httpd->process_post(httpd, c))
				{
					httpd_set500(httpd);
					httpd->outputting = 1;
				}
			}
		}

	}
}

void http_daemon_output(httpd_state_t *httpd)
{
    int res;

#if defined(HTTPD_DEBUG_DAEMON_OUTPUT)
	PUTS("DAEMON OUPUT\r\n");
#endif

	if (0 != httpd->response_header_length)
	{
		if (httpd->response_header_index < httpd->response_header_length)
		{
			res = socket_write_nonblocking(
							httpd->sd,
							httpd->output_header_buffer + httpd->response_header_index,
							httpd->response_header_length - httpd->response_header_index);
#if defined(HTTPD_DEBUG_DAEMON_OUTPUT)
			PRINTF("Writing response header: res = %d\r\n", res);
#endif
			if (API_EAGAIN == res)
			{
				return;
			}

			httpd_set_internal_timestamp(httpd);

			if (0 >= res)
			{
				httpd->done = 1;
				return;
			}
			httpd->response_header_index += res;
			return;
		}
	}

	if ((0 != httpd->response) && (0 != httpd->response_length))
	{
		if (httpd->response_index < httpd->response_length)
		{
			res = socket_write_nonblocking(
							httpd->sd,
							httpd->response + httpd->response_index,
							httpd->response_length - httpd->response_index);
#if defined(HTTPD_DEBUG_DAEMON_OUTPUT)
			PRINTF("Writing response body: res = %d\r\n", res);
#endif
			if (API_EAGAIN == res)
			{
				return;
			}

			if (0 >= res)
			{
				httpd->done = 1;
				return;
			}

			httpd->response_index += res;
			if (httpd->response_index == httpd->response_length)
			{
				httpd->done = 1;
			}
			return;
		}
	}
	httpd->done = 1;
}
// ---------------------------------------------------------------------------------------
// Recycle the socket as soon as it is closed.
static void set_linger(int sd, int linger_time)
{
	int res;
	struct linger l;
	l.l_onoff = 1;
	l.l_linger = linger_time;
	res = setsockopt(sd, SOL_SOCKET, SO_LINGER, &l, sizeof(l));
#if defined(HTTPD_DEBUG_SOCKOPTS)
	PRINTF("setsockopt(sd, SOL_SOCKET, SO_LINGER, {%d, %d}, ..) = %d\r\n", l.l_onoff, l.l_linger, res);
#else
	(void)res;
#endif
}

static void tweak_keepalive(int sd)
{
	int res;
	int tmp;
	tmp = 1;
	socklen_t ol = sizeof(int);
	res = getsockopt(sd, SOL_SOCKET, SO_KEEPALIVE, &tmp, &ol);
#if defined(HTTPD_DEBUG_SOCKOPTS)
	PRINTF("getsockopt(sd, SOL_SOCKET, SO_KEEPALIVE,..) = %d, val = %d\r\n", res, tmp);
#endif

	tmp = 1;
	res = setsockopt(sd, SOL_SOCKET, SO_KEEPALIVE, &tmp, sizeof(int));
#if defined(HTTPD_DEBUG_SOCKOPTS)
	PRINTF("setsockopt(sd, SOL_SOCKET, SO_KEEPALIVE,..) = %d\r\n", res);
#endif

	tmp = 600;
	res = setsockopt(sd, IPPROTO_TCP, TCP_KEEPIDLE, &tmp, sizeof(int));
#if defined(HTTPD_DEBUG_SOCKOPTS)
	PRINTF("setsockopt(sd, IPPROTO_TCP, TCP_KEEPIDLE, %d, ..) = %d\r\n", tmp, res);
#endif

	tmp = 60;
	res = setsockopt(sd, IPPROTO_TCP, TCP_KEEPINTVL, &tmp, sizeof(int));
#if defined(HTTPD_DEBUG_SOCKOPTS)
	PRINTF("setsockopt(sd, IPPROTO_TCP, TCP_KEEPINTVL, %d, ..) = %d\r\n", tmp, res);
#endif

	tmp = 8;
	res = setsockopt(sd, IPPROTO_TCP, TCP_KEEPCNT, &tmp, sizeof(int));
#if defined(HTTPD_DEBUG_SOCKOPTS)
	PRINTF("setsockopt(sd, IPPROTO_TCP, TCP_KEEPCNT, %d, ..) = %d\r\n", tmp, res);
#else
	(void)res;
#endif
}

//httpd_state_t httpd_state0 = { httpd_verb_undefined, 0, 0, 0 };

#define HTTDP_NUMBER_OF_CONNECTIONS 2
httpd_state_t httpd_connections[HTTDP_NUMBER_OF_CONNECTIONS];

uint32_t httpd_max_idle_time = HTTPD_MAX_IDLE_TIME;

static void httpd_initialize_httpd_state(httpd_state_t *httpd)
{
	memset(httpd, 0, sizeof(httpd_state_t));
	httpd->verb = httpd_verb_undefined;
	httpd->sd = -1;
	httpd->max_idle_time = (0 == httpd_max_idle_time) ? (HTTPD_MAX_IDLE_TIME) : httpd_max_idle_time;
}

static httpd_state_t *httpd_find_unused_connection(void)
{
	int i;
	httpd_state_t *httpd;
	for (i = 0; i < HTTDP_NUMBER_OF_CONNECTIONS; i++)
	{
		httpd = &httpd_connections[i];
		if (-1 == httpd->sd)
		{
			return httpd;
		}
	}
	return 0;
}

select_handle_t sh;

// -------------------------------------------------------------------------------------------
//
// Evict a client (usually for being idle for too long).
//
void httpd_evict_client(httpd_state_t *httpd)
{
	if (0 > httpd->sd) // Already cleaned up.
	{
		return;
	}

#if defined(HTTPD_VERBOSE_EVICTIONS)
		PRINTF("HTTPD: Evicting client httpd[%d].\r\n", httpd->sd);
#endif

	// Allow lingering of evicted client's socket, just set it to something small.
	// With zero linger time we tend to receive packets after the socket is gone,
	// since we somewhat forcefully close the connection since the other side is
	// not actually talking to us.
	// Apparently it can happen even if there is some linger time,
	// just perhaps not as often.
	//
	set_linger(httpd->sd, 4);

	// Send a FIN now.
	socket_shutdown(httpd->sd, SHUT_WR);

	// Don't monitor the socket when we call select.
	socket_select_handle_remove_sd(&sh, httpd->sd);

	// Just close the socket and clean up the client structure.
	(void)socket_close(httpd->sd);
	httpd_initialize_httpd_state(httpd);
}

// Update the last activity field so we can see which connections are inactive,
// in case we want to evict one.
void httpd_set_internal_timestamp(httpd_state_t *httpd)
{
	OS_SYS_Time now = OS_SYS_GET_TIME_TICKS();
	httpd->time_of_last_activity = OS_SYS_TICKS_TO_MS(now);
}

// Calculate how long a client has been idle.
uint32_t httpd_get_idle_time(httpd_state_t *httpd)
{
	OS_SYS_Time now = OS_SYS_GET_TIME_TICKS();
	return OS_SYS_TICKS_TO_MS(now) - httpd->time_of_last_activity;
}
// -------------------------------------------------------------------------------------------
void httpd_init_scripting(void)
{
	int res;
	struct forth_runtime_context *ctx;
	const web_file_header_t *initscript;
	unsigned int output_length = FORTH_SCRIPT_OUTPUT_BUFFER_SIZE;

	forth_scripting_init(FORTH_SCRIPT_CONTEXT_INDEX_HTTPD);

	initscript = http_get_initscript();
	if (0 == initscript)
	{
		return;
	}

	ctx = forth_scripting_get_context_by_index(FORTH_SCRIPT_CONTEXT_INDEX_HTTPD);
	if (0 != ctx)
	{
		//forth_run_script(ctx, cmd, strlen(cmd), script_output_buffer, &output_length);
		res = forth_run_script(ctx, httpd_web_file_content(initscript), initscript->length, script_output_buffer, &output_length);

		if (0 != res)
		{
			PRINTF("WARNING: HTTPD Initialization script has returned %d\r\n", res);
		}
	}
}

// The main HTTPD loop.
// After initialization, we check and service the listening socket and all the clients in a non-blocking
// manner, thus one thread can serve more than one client at a time.
// This is less resource hungry than 'forking' a separate thread for each client,
// but it is probably not the best method for heavy traffic.
//
void httpd_loop(void *p)
{
	struct sockaddr_in address;
	socklen_t addrlen = sizeof(address);
	httpd_state_t *httpd;
	socket_rw_sets_t select_results;
	int is_readable;
	int is_writeable;
	int res, s, sc, i;
	int fresh_out_of_client_slots = 0;
	int already_out_of_client_slots = 0;
	uint32_t delay_ms = 0;

	for (i = 0; i < HTTDP_NUMBER_OF_CONNECTIONS; i++)
	{
		httpd = &httpd_connections[i];
		httpd_initialize_httpd_state(httpd);
	}

	httpd_init_scripting();

	res = socket_select_handle_init(&sh);
	PRINTF("socket_select_handle_init() has returned %d\r\n", res);

	if (0 > res)
	{
		return;
	}

	s = tcp_server_socket(HTTP_SERVER_PORT, HTTDP_NUMBER_OF_CONNECTIONS);

	if (0 > s)
	{
		PUTS("httpd_loop(): Failed to create server socket\r\n");
		socket_select_handle_release(&sh);
		return;
	}


	PRINTF("httpd is listening on socket %d\r\n", s);

	res = socket_select_handle_add_sd(&sh, s, 1, 0);

	if (0 > res)
	{
#if defined(HTTPD_VERBOSE_SELECT)
		PRINTF("ERROR: socket_select_handle_add_sd() returned=%d\r\n", res);
#endif
		socket_close(s);
		socket_select_handle_release(&sh);
		return;
	}

#if defined(HTTPD_VERBOSE_SELECT)
	PRINTF("Read  set: 0x%08x\r\n", sh.wait_sets.read_set);
	PRINTF("Write set: 0x%08x\r\n", sh.wait_sets.write_set);
#endif

	while (1)
	{
		fresh_out_of_client_slots = 0;

		if (0 != delay_ms)
		{
			// This is to prevent churning and burning all CPU cycles when the
			// HTTP server runs out of resources or waiting for a socket close
			// while socket_select() keeps returning (since the socket is still readable/writable).
			// We want to reduce looping without getting any work done so that lower priority threads
			// have a chance to run.
			OS_SYS_MS_SLEEP(delay_ms);
			delay_ms = 0;
		}

		res = socket_select(&sh, &select_results, OS_SYS_TIMEOUT_FOREVER);
#if defined(HTTPD_DEBUG_LOOP)
		PRINTF("socket_select() has returned=%d\r\n", res);
#endif
		if (0 > res)
		{
			continue;
		}

		res = socket_select_check_result(&select_results, s, &is_readable, &is_writeable);

#if defined(HTTPD_DEBUG_LOOP)
		PRINTF("Listening[%s]: res = %d, is_readable = %d, is_writable = %d\r\n", s, res, is_readable, is_writeable);
#endif

		if ((0 == res) && is_readable)
		{
			httpd = httpd_find_unused_connection();

			if (0 != httpd)
			{
				sc = socket_accept(s, (struct sockaddr *)&address, &addrlen, 0);

				if (0 > sc)
				{
#if defined(HTTPD_VERBOSE_ACCEPT)
					PRINTF("ERROR: socket_accept() returned=%d\r\n", sc);
#endif
					continue;
				}
#if defined(HTTPD_DEBUG_LOOP)
				else
				{
					PRINTF("Accepted socket = %u\r\n", sc);
				}
#endif
				set_linger(sc, 0);
				tweak_keepalive(sc);

				httpd->sd = sc;

				httpd_set_internal_timestamp(httpd);

				res = socket_select_handle_add_sd(&sh, sc, 1, 0);
				if (0 > res)
				{
#if defined(HTTPD_VERBOSE_SELECT)
					PRINTF("ERROR: socket_select_handle_add_sd() returned=%d\r\n", res);
#endif
				}
			}
			else
			{
				fresh_out_of_client_slots = 1;

				delay_ms = (delay_ms < 10) ? 10 : delay_ms;

				if (!already_out_of_client_slots)
				{
					PUTS("WARNING: HTTPD has run out of client slots!\r\n");
				}
			}
		}

		already_out_of_client_slots = fresh_out_of_client_slots;

		for (i = 0; i < HTTDP_NUMBER_OF_CONNECTIONS; i++)
		{
			httpd = &httpd_connections[i];

			if (0 > httpd->sd)
			{
				// sd < 0 means it is intentionally set to something invalid (-1)
				// to indicate that the slot is empty.
				continue;
			}

			res = socket_select_check_result(&select_results, httpd->sd, &is_readable, &is_writeable);

			if (0 == res)
			{
#if defined(HTTPD_DEBUG_LOOP)
				PRINTF("Client[%d]: res = %d, is_readable = %d, is_writable = %d, request_done = %d, outputting = %d, done=%d idle = %u\r\n",
						httpd->sd, res, is_readable, is_writeable, httpd->request_done, httpd->outputting, httpd->done,
						httpd_get_idle_time(httpd));
				socket_debug_print(httpd->sd);
#endif
				if (fresh_out_of_client_slots && !is_readable && !is_writeable)
				{
					if (httpd_get_idle_time(httpd) > httpd->max_idle_time)
					{
						// The client is not communicating, it had no activity for a while.
						// We have also run out of client structures, so evict the client that
						// is doing nothing so that its handle can be reused.
						//
						// NOTE: I am not 100% sure if this is the proper solution, or it is hiding a deeper problem.
						// But there seem to be established socket connections with no traffic while
						// the browser keeps opening new ones.
						// This is a way to at least keep things moving.
						httpd_evict_client(httpd);
					}
				}

				if (is_readable)
				{
					if (httpd->request_done)
					{
						http_daemon_input_body(httpd);
					}
					else
					{
						http_daemon_input_header(httpd);
					}

					if (httpd->outputting)
					{
						socket_select_handle_remove_sd(&sh, httpd->sd);
						socket_select_handle_add_sd(&sh, httpd->sd, 0, 1);
					}
				}

				if (is_writeable)
				{
					http_daemon_output(httpd);
					if (httpd->done)
					{
						socket_shutdown(httpd->sd, SHUT_WR);
					}
				}

				if (httpd->done)
				{
					res = socket_check_flushed(httpd->sd);
					set_debug_reg(2, res);
#if defined(HTTPD_DEBUG_LOOP)
					PRINTF("flush res = %d\r\n", res);
#endif
					if (API_EAGAIN != res)
					{
						socket_select_handle_remove_sd(&sh, httpd->sd);
						res = socket_close(httpd->sd);
						httpd_initialize_httpd_state(httpd);
#if defined(HTTPD_DEBUG_LOOP)
						PRINTF("socket_close() has returned = %d\r\n", res);
#endif
					}
					else
					{
						socket_select_handle_remove_sd(&sh, httpd->sd);
						//socket_select_handle_add_sd(&sh, httpd->sd, 1, 0);
						socket_select_handle_add_sd(&sh, httpd->sd, 0, 1);
						delay_ms = (delay_ms < 10) ? 10 : delay_ms;
					}
				}
			}
		}
	}
}
