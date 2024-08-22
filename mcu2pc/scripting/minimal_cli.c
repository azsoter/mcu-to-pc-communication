/*
* cli.c
*
*  Created on: Sep 24, 2020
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
#include <os_sys.h>

#if defined(CONFIG_HAS_CLI) && !defined(CONFIG_CLI_FORTH)

#include <packetized.h>

#include <printing.h>
#include <cli.h>
#include <prototest.h>

// Minimal command line interpreter

#define CLI_BUFFER_LENGTH 256

char cli_buffer[CLI_BUFFER_LENGTH];
uint32_t cli_len = 0;

static OS_SYS_Semaphore semCli;
static OS_SYS_Semaphore cliBufferLock;

PacketizedProtoHandler_t *protoHandlerForCli = 0;

//void SignalCli(void)
//{
//	OS_SYS_POSTSEMAPHORE(semCli);
//}

char cli_output_buffer[256];


void commandInterpreter(void)
{
	static uint32_t cnt = 0;
	uint8_t *reply = (uint8_t *)cli_output_buffer;
	//int len;
	PRINTF("cli_buffer = %s\r\n", cli_buffer);

	if (0 == strcmp(".hello", cli_buffer))
	{
		//packetized_SendPrint(protoHandlerForCli, "Hello World.");
		// packetized_SendReply(pph, h, buffer, h->payloadLength);
		SNPRINTF(cli_output_buffer, sizeof(cli_output_buffer), "Hello World! -- (%08x)\r\n", cnt++);
		//reply = "Hello World!";
		packetized_SendResponsePacket(protoHandlerForCli, 0, PACKET_ROUTING_COMMAND, PACKET_TYPE_COMMAND_CLI, reply, strlen((char *)reply));

	}
	else if (0 == strcmp("proto-test", cli_buffer))
	{
		sendTestPacket(protoHandlerForCli);
	}
	else if (0 == strcmp("timed-echo", cli_buffer))
	{
		sendLowLevelEchoRequest(protoHandlerForCli);
	}
	else if (0 == strcmp("copy-test", cli_buffer))
	{
		copyTest(protoHandlerForCli);
	}
	else
	{
		reply = (uint8_t *)"Syntax Error....";
		packetized_SendResponsePacket(protoHandlerForCli, 0, PACKET_ROUTING_COMMAND, PACKET_TYPE_COMMAND_CLI, reply, strlen((char *)reply));
	}
}

void cli_loop(void *p)
{
	while (1)
	{
		OS_SYS_GETSEMAPHORE(semCli, OS_SYS_TIMEOUT_FOREVER); // Wait for something to do.
		commandInterpreter();
		protoHandlerForCli = 0;
		OS_SYS_POSTSEMAPHORE(cliBufferLock); // Release the buffer.
	}
}

int packetized_Processheader_Command(PacketizedProtoHandler_t *pph, const PacketHeader_t *h, uint16_t extended_type, uint8_t **buffer)
{
	// PRINTF("%s(,,%04x,%p)\r\n",__FUNCTION__,extended_type,buffer);

	switch(extended_type)
	{
		case (PACKET_TYPE_COMMAND_CLI):
		case (PACKET_TYPE_COMMAND_CLI_CONSOLE):
				if (h->payloadLength >= CLI_BUFFER_LENGTH) // Leave one byte at the end for '\0'.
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
				OS_SYS_GETSEMAPHORE(cliBufferLock, OS_SYS_TIMEOUT_FOREVER); // Lock the buffer and other variables.
				cli_len = h->payloadLength;
				*buffer = (uint8_t *)cli_buffer;
				return PACKET_HEADER_PROCESS_PENDING;

	}
	return PACKET_HEADER_PROCESS_UNKNOWN;	// Packet wasn't processed, it is not recognized.
}

int packetized_ProcessPayload_Command(PacketizedProtoHandler_t *pph, const PacketHeader_t *h, uint16_t extended_type, const uint8_t *buffer)
{
	switch(extended_type)
	{
		case (PACKET_TYPE_COMMAND_CLI):
		case (PACKET_TYPE_COMMAND_CLI_CONSOLE):
			protoHandlerForCli = pph;
			cli_buffer[cli_len] = '\0'; // Append a zero byte, this is just a temporary hack.
			OS_SYS_POSTSEMAPHORE(semCli); // Signal the command interpreter task that there is something to do.
		 	// Technically the command is still being processed but it is no longer a concern of the communication protocol.
		 	// So just return that the protocol does not need to do anything.
			// The assumption is that any reply will be send by the command interpreter subsystem.
			return PACKET_PAYLOAD_PROCESS_FINISHED;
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
	// Do nothing for now.
}

int packetized_Handle_Solicit_Command(PacketizedProtoHandler_t *pph, uint8_t type, const uint8_t *buffer, uint32_t length)
{
	// Do nothing for now, just return an error.
	return -1;
}

int CliInit(void)
{
	OS_SYS_CREATESEMAPHORE(cliBufferLock, 1);
	OS_SYS_CREATESEMAPHORE(semCli, 0);
	return 0;
}
#endif
