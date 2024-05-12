/*
 * remote_printing.h
 *
 *  Created on: Sep 24, 2020
 *      Author: Andras Zsoter andras.zsoter@aequorix.com
 *
 *      Copyright (c) Andras Zsoter 2020-2022. All rights reserved.
 */

#ifndef REMOTE_PRINTING_H_
#define REMOTE_PRINTING_H_

#ifdef __cplusplus
extern "C" {
#endif

extern int remote_printf(PacketizedProtoHandler_t *pph, const char *format, ...);
extern int error_printf(PacketizedProtoHandler_t *pph, const char *format, ...);
extern int debug_printf(PacketizedProtoHandler_t *pph, const char *format, ...);

extern int RemotePrintingInit(void);


#ifdef __cplusplus
}
#endif

#endif /* REMOTE_PRINTING_H_ */
