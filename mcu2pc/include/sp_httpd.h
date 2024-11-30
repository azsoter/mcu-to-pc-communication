/*
* sp_httpd.h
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

#ifndef SP_HTTPD_H_
#define SP_HTTPD_H_

#ifdef __cplusplus
extern "C" {
#endif

#include <network_config.h>
#if defined(CONFIG_INCLUDE_HTTPD)

#include <stdint.h>
#include <stddef.h>

enum httpd_verb
{
	httpd_verb_undefined = 0,
	httpd_verb_get,
	httpd_verb_head,
	httpd_verb_post
};

#define HTTPD_INPUT_BUFFER_SIZE 256
#define HTTPD_SUPPORTED_PATH_LENGTH 128
#define HTTPD_OUTPUT_HEADER_BUFFER_SIZE 256
#define HTTPD_DYNAMIC_OUTPUT_BUFFER_SIZE 2560
#define HTTP_MAX_FORM_ITEMS 16

struct web_file_header
{
	void    *next;
	uint32_t length;
	char     name[];
};
typedef struct web_file_header web_file_header_t;

extern const char *httpd_web_file_content(const web_file_header_t *f);
extern const web_file_header_t *http_find_file(const char *filename);
extern const web_file_header_t *http_get_initscript(void);

struct httpd_form_item
{
	char *name;
	char *value;
};
typedef struct httpd_form_item httpd_form_item_t;

struct httpd_state
{
	int sd;
	enum httpd_verb verb;
	uint8_t state;
	unsigned int start_line_done:1;
	unsigned int input_overrun:1;
	unsigned int path_defined:1;
	unsigned int eol:1;
	unsigned int request_done:1;
	unsigned int outputting:1;
	unsigned int done:1;
	unsigned char percent_esc_index;
	unsigned char percent_escaped_char;
	uint32_t content_length;
	const web_file_header_t *script;
	int (*process_post)(struct httpd_state *, char);
	uint32_t last_4_chars;
	unsigned int input_chars;
	unsigned int input_processed;
	char input[HTTPD_INPUT_BUFFER_SIZE];
	char path[HTTPD_SUPPORTED_PATH_LENGTH];
	char output_header_buffer[HTTPD_OUTPUT_HEADER_BUFFER_SIZE];
	char output[HTTPD_DYNAMIC_OUTPUT_BUFFER_SIZE];
	size_t response_header_length;
	size_t response_header_index;
	const char *response;
	size_t response_length;
	size_t response_index;
	const char *response_content_type; // Used by script.
	httpd_form_item_t form_items[HTTP_MAX_FORM_ITEMS];
	unsigned int form_item_count;
	unsigned int max_age;
	uint32_t time_of_last_activity;	// System time in milliseconds.
	uint32_t max_idle_time; // In milliseconds.
};

#define HTTPD_MAX_IDLE_TIME 8000 /* 8 seconds, after that if a new client is trying to connect an idle client gets evicted. */
extern uint32_t httpd_max_idle_time;

typedef struct httpd_state httpd_state_t;
#define HTTPD_SPACE 0x20

extern void httpd_set_content_type_html(httpd_state_t *httpd);
extern void httpd_set_content_type_plaintext(httpd_state_t *httpd);
extern const char *http_find_form_item(httpd_state_t *httpd, const char *name, unsigned int name_length);

extern void httpd_loop(void *p);

#endif // defined(CONFIG_INCLUDE_HTTPD)

#ifdef __cplusplus
}
#endif

#endif /* SP_HTTPD_H_ */
