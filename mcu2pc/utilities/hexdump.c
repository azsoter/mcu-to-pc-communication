/*
* hexdump.c
*
*  Created on: Dec 11, 2024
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

#include <printing.h>

// Just creating a permanent home for HexDump().

void HexDump(const uint8_t *data, int length)
{
	char str[9];
	int i, j;
	char c;
	if (0 >= length)
	{
		return;
	}

	PUTS("\r\n");
	for (i = 0; i < length; i += 8)
	{
		PRINTF("%08x %08x: ", i, (data + i));

		for (j = 0; j < 8; j++)
		{
			if ((i + j) >= length)
			{
				board_printf("   ");
			}
			else
			{
				c = data[i + j];
				PRINTF("%02x ",c);
				str[j] = ((31 < c) && (128 > c)) ? c : '.';
				str[j+1] = 0;
			}
		}
		PRINTF("-- %s\r\n", str);
	}
}
