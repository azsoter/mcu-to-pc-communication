/*
 * api_error.h
 *
 *  Created on: Dec 9, 2020
 *      Author: Andras Zsoter
 *
 *      Copyright (c) Andras Zsoter 2020-2025.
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

#ifndef API_ERROR_H_
#define API_ERROR_H_

#ifdef __cplusplus
extern "C" {
#endif

#if 0
// Here the assumption is that errno values are positive, this should be true according to POSIX specifications.
#include <errno.h>

#define API_EAFNOSUPPORT (-(EAFNOSUPPORT))
#define API_ENFILE       (-(ENFILE))
#define API_EINVAL       (-(EINVAL))
#define API_EAGAIN       (-(EAGAIN))
#define API_EBADF        (-(EBADF))
#define API_EBUSY        (-(EBUSY))
#define API_EISCONN      (-(EISCONN))
#define API_ENOTCONN	 (-(ENOTCONN))
#define API_ECONNREFUSED (-(ECONNREFUSED))
#define API_ENOMEM       (-(ENOMEM))
#define API_ETIMEDOUT    (-(ETIMEDOUT))
#define API_EADDRINUSE   (-(EADDRINUSE))
#define API_ENETUNREACH  (-(ENETUNREACH))
#define API_ENOTSOCK     (-(ENOTSOCK))
#define API_EFAULT       (-(EFAULT))
#define API_ENOPROTOOPT  (-(ENOPROTOOPT))
#else

#define API_ENOENT             -2  // No such file or directory.
#define API_EINTR              -4  // Interrupted system call.
#define API_ENXIO              -6  // No such device or address.
#define API_EBADF              -9  // Bad file number.
#define API_EAGAIN            -11  // Operation would block.
#define API_ENOMEM            -12  // Out of memory.
#define API_EACCES            -13  // Permission denied.
#define API_EFAULT            -14  // Bad address.
#define API_EBUSY             -16  // Device or resource busy.
#define API_EINVAL            -22  // Invalid argument.
#define API_ENFILE		      -23  // System-wide number of open file descriptors have been reached.
#define API_EDOM		      -33  // Domain error (e.g. square root of as negative number).
#define API_ERANGE	    	  -34  // Argument is outside range.
#define API_EPIPE             -32  // Broken pipe.
#define API_EFPOS		      -35  // File positioning error.
#define API_ENAMETOOLONG	  -36  // Name too long.
#define API_ERESTART          -85  // Interrupted system call should be restarted.
#define API_ENOTSOCK          -88  // Socket operation on non-socket.
#define API_EDESTADDRREQ      -89  // Destination address required.
#define API_EMSGSIZE          -90  // Message too long.
#define API_EPROTOTYPE        -91  // Protocol wrong type for socket.
#define API_EPROTONOSUPPORT   -93  // Protocol not supported.
#define API_EOPNOTSUPP        -95  // Operation not supported on transport endpoint.
#define API_EPFNOSUPPORT      -96  // Protocol family not supported.
#define API_EAFNOSUPPORT      -97  // Address family not supported.
#define API_EADDRINUSE        -98  // Address already in use.
#define API_EADDRNOTAVAIL     -99  // Cannot assign requested address.
#define API_ENETDOWN         -100  // Network is down.
#define API_ENETUNREACH      -101  // Network is unreachable.
#define API_ENOBUFS          -105  // No buffer space available.
#define API_EISCONN          -106  // Transport endpoint already connected.
#define API_ENOTCONN         -107  // Transport endpoint is not connected.
#define API_ENOPROTOOPT      -109  // Protocol not available.
#define API_ETIMEDOUT        -110  // Connection timed out.
#define API_ECONNREFUSED     -111  // Connection refused.
#define API_EHOSTDOWN        -112  // Host is down.
#define API_EHOSTUNREACH     -113  // No route to host.
#define API_EALREADY         -114  // Operation already in progress.
#define API_EINPROGRESS      -115  // Operation now in progress.
#define API_EWOULDBLOCK   API_EAGAIN  // Operation would block.
#endif

#ifdef __cplusplus
}
#endif

#endif /* API_ERROR_H_ */
