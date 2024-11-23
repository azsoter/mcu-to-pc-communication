/*
* dns_common.c
*
*  Created on: Nov 01, 2024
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
#include <network_config.h>

#if defined(NETWORK_MDNS_SUPPORT) || defined(NETWORK_DNS_SUPPORT)
#include <string.h>
#include <ctype.h>
#include <dns_internal.h>
#include <api_error.h>
#include <managed_buffers.h>
#include <buffer_utilities.h>

// Skip a name that is encoded as a series of labels (count + characters).
// DNS Labels are at most 63 characters long.
//
const uint8_t *dns_skip_name(const uint8_t *p, const uint8_t *end)
{
	uint8_t c;

	if (p >= end)
	{
		return end;
	}

	while(1)
	{
		c = *p++;

		if (DNS_COMPRESSED_NAME_POINTER_BITS_MASK == (DNS_COMPRESSED_NAME_POINTER_BITS_MASK & c))
		{
			// Label is a pointer.
			return ((p + 1) < end) ? (p + 1) : end;
		}

		if (0 == c)
		{
			return p;
		}

		p += c;

		if (p >= end)
		{
			return end;
		}
	}
}

// Return zero if the labels don't match and non-zero if they match.
int dns_are_labels_equal(const uint8_t *label1, const uint8_t *label2)
{
	if (label1[0] != label2[0]) // Labels of different length are not equal.
	{
		return 0;
	}

	if (0 == label1[0]) // Two empty (zero length) labels are equal.
	{
		return 1;
	}

	return (0 == strncasecmp((const char *)(label1 + 1), (const char *)(label2 + 1), label1[0]));
}

// Uncompress a domain name included in a message.
// The buffer passed to this routine is a fixed length defined as DNS_DOMAIN_BUFFER_SIZE.
// It returns -1 if decompression has failed, such as a compressed field has the wrong offset or we ran out of buffer space.
// We probably will want to ignore those packets anyway.
// On success it returns the length of the uncompressed domain name.
int dns_uncompress_domain(const uint8_t *msg, int ix, int length, uint8_t *buffer, int buffer_length)
{
	uint8_t c;
	int out_cnt = 0;

	if (ix >= length)
	{
		return -1;
	}

	while(1)
	{
		c = msg[ix++];

		if (DNS_COMPRESSED_NAME_POINTER_BITS_MASK == (DNS_COMPRESSED_NAME_POINTER_BITS_MASK & c))
		{
			if (ix >= length)
			{
				return -1;
			}

			ix = (256 * ((~DNS_COMPRESSED_NAME_POINTER_BITS_MASK) & c)) + msg[ix + 1];

			if (ix >= length)
			{
				return -1;
			}
		}
		else
		{
			buffer[out_cnt++] = c;

			if (0 == c)	// Last label has zero length.
			{
				return out_cnt;
			}
			else
			{
				if ((out_cnt + c) >= buffer_length)
				{
					return -1;	// Failed to copy.
				}

				if ((ix + c) >= length)
				{
					return -1; // We ran out of input.
				}

				while(c--)
				{
					buffer[out_cnt++] = msg[ix++];
				}
			}
		}
	}
}

// Check if two domains are the same.
// Return non-zero if they are equal and zero if they are not the same.
//
int dns_are_domains_equal(const uint8_t *d1, const uint8_t *d2)
{
	while (1)
	{
		if ((0 == *d1) && (0 == *d2))
		{
			return 1;
		}

		if (!dns_are_labels_equal(d1, d2))
		{
			return 0;
		}

		d1 += d1[0] + 1;
		d2 += d2[0] + 1;
	}
}

// Convert a label into a number. Label is assumed to be a decimal number representing a byte.
// Return the resulting number or -1 is there was an error (e.g. a character inside the label is not a digit).
//
int dns_label_to_number(const uint8_t *p)
{
	uint8_t res = 0;
	uint8_t d;
	uint8_t length = *p++;
	while(length--)
	{
		d = *p++;
		if (!isdigit(d))
		{
			return -1;
		}
		res = (10 * res) + (d - '0');
	}
	return res;
}

// Convert a label containing one hex digit into a number.
// Return the resulting number or -1 is there was an error (e.g. a character inside the label is not a digit).
//
int dns_label_to_hex_digit(const uint8_t *p)
{
	uint8_t length = *p++;
	uint8_t c;

	if (1 != length)
	{
		return -1;
	}

	c = *p++;

	if (!isxdigit(c))
	{
		return -1;
	}

	return isdigit(c) ? c - '0' : 10 + (toupper(c) - 'A');
}
// -------------------------------------------------------------------------------------------------------------------
int dns_domain_name_to_labels(uint8_t *p, const char *host_name, const char *end)
{
	uint8_t c;
	uint8_t *start = p;
	uint8_t *cnt;

	if ((end <= host_name) || (0 == host_name) || (0 == p))
	{
		return API_EINVAL;
	}

	if ((DNS_MAX_DOMAIN_NAME_LENGTH) <= (end - host_name)) // We do need an extra byte when encode a name as labels as opposed to dotted, hence the <=.
	{
		return API_ENAMETOOLONG;
	}

	cnt = p;
	*p++ = 0;

	while(host_name < end)
	{
		c = (uint8_t)(*host_name++);

		if ('.' != c)
		{
			*p++ = c;
			*cnt += 1;

			if (63 < *cnt) // DNS label length is restricted to 63 characters.
			{
				return API_ENAMETOOLONG;
			}
		}
		else
		{
			cnt = p;
			*p++ = 0;
		}
	}

	if (0 != *cnt)
	{
		*p++ = 0;
	}

	return p - start;
}

// ----------------------------------------------------------------------------------------------------------------------
// Build a DNS request to resolve a host name.
// Name is passed to it as a series of labels (i.e. it just needs to be copied to the query.
//
int build_dns_hostname_resolution_request(buffer_header_t *mb, uint16_t id, uint16_t query_type, const uint8_t *dns_domain_name, int name_length)
{
	dns_header_t *h;
	int res;

	if ((0 == mb) || (0 == dns_domain_name) || (0 >= name_length))
	{
		return -1;
	}

	h = (dns_header_t *) &(mb->data[mb->data_length]);
	mb->data_length += sizeof(dns_header_t);
	memset(h, 0, sizeof(dns_header_t));

#if defined(DNS_VERBOSE)
	PRINTF("%s: ID = 0x%04x\r\n", __FUNCTION__, id);
#endif

	h->id = htons(id);
	h->qdcount = htons(1);
	h->flags = htons(DNS_HEADER_RD);

	res = Buffer_AppendBytes(mb, dns_domain_name, name_length);

	if (0 > res)
	{
		return -1;
	}

	if (0 >= Buffer_AppendChar(mb, (uint8_t)(query_type >> 8)))
	{
		return -1;
	}

	if (0 >= Buffer_AppendChar(mb, (uint8_t)query_type))
	{
		return -1;
	}

	if (0 >= Buffer_AppendChar(mb, (uint8_t)((DNS_QCLASS_IN) >> 8)))
	{
		return -1;
	}

	if (0 >= Buffer_AppendChar(mb, (uint8_t)(DNS_QCLASS_IN)))
	{
		return -1;
	}

	return 0;
}

// -------------------------------------------------------------------------------------------------------------------
// Create a response header.
// It is really used for mDNS since we are not actually running a DNS server.
//
int dns_append_response_header(uint8_t *p, uint16_t rr_type, uint16_t rr_class, uint32_t ttl, uint16_t data_length)
{
	*p++ = (uint8_t)(rr_type >> 8);
	*p++ = (uint8_t)rr_type;
	*p++ = (uint8_t)(rr_class >> 8);
	*p++ = (uint8_t)rr_class;
	*p++ = (uint8_t)(ttl >> 24);
	*p++ = (uint8_t)(ttl >> 16);
	*p++ = (uint8_t)(ttl >> 8);
	*p++ = (uint8_t)ttl;
	*p++ = (uint8_t)(data_length >> 8);
	*p++ = (uint8_t)data_length;
	return DNS_ANSWER_HEADER_SIZE;
}
// ------------------------------------------------------------------------------------------------------------------

#endif
