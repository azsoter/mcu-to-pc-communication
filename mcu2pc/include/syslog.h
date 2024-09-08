/*
* syslog.h
*
*  Created on: Sep 07, 2024
*      Author: Andras Zsoter andras.zsoter@aequorix.com
*
*      Copyright (c) Andras Zsoter 2024.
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

#ifndef SYSLOG_H_
#define SYSLOG_H_

#ifdef __cplusplus
extern "C" {
#endif

#include <network_config.h>

#if defined(SYSLOG_SUPPORT)
#include <stdarg.h>

// https://datatracker.ietf.org/doc/html/rfc5424

// Macro names are the same as used by POSIX.

// Severities:
#define LOG_EMERG	0x00	// Emergency: system is unusable
#define LOG_ALERT	0x01	// Alert: action must be taken immediately
#define LOG_CRIT	0x02	// Critical: critical conditions
#define LOG_ERR		0x03	// Error: error conditions
#define LOG_WARNING	0x04	// Warning: warning conditions
#define LOG_NOTICE	0x05	// Notice: normal but significant condition
#define LOG_INFO	0x06	// Informational: informational messages
#define LOG_DEBUG	0x07	// Debug: debug-level messages

// %m is not supported in format, we don't really have errno anyway.
//
extern void vsyslog(int priority, const char *format, va_list ap);
extern void syslog(int priority, const char *format, ...);

#endif

#ifdef __cplusplus
}
#endif

#endif /* SYSLOG_H_ */
