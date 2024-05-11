/*
 * cli.h
 *
 *  Created on: Sep 24, 2020
 *      Author: Andras Zsoter andras.zsoter@aequorix.com
 *
 *      Copyright (c) Andras Zsoter 2020-2024. All rights reserved.
 */

#ifndef CLI_H_
#define CLI_H_

#ifdef __cplusplus
extern "C" {
#endif

#include <packetized.h>

#if defined(CONFIG_HAS_CLI)
// Command line interpreter.

extern int CliInit(void);
extern void cli_loop(void *p);
// extern void SignalCli(void);

extern int packetized_Processheader_Command(PacketizedProtoHandler_t *pph, const PacketHeader_t *h, uint16_t extended_type, uint8_t **buffer);
extern int packetized_ProcessPayload_Command(PacketizedProtoHandler_t *pph, const PacketHeader_t *h, uint16_t extended_type, const uint8_t *buffer);
extern int packetized_CleanupUnprocessed_Command(PacketizedProtoHandler_t *pph, const PacketHeader_t *h, uint16_t extended_type, const uint8_t *buffer);
extern int packetized_Handle_Solicit_Command(PacketizedProtoHandler_t *pph, uint8_t type, const uint8_t * buffer, uint32_t length);
extern void packetized_UserBreak_Command(PacketizedProtoHandler_t *pph);

#endif

#ifdef __cplusplus
}
#endif

#endif /* CLI_H_ */
