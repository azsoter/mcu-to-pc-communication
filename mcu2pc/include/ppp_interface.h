/*
 * ppp_interface.h
 *
 *  Created on: Oct 18, 2023
 *      Author: Andras Zsoter andras.zsoter@aequorix.com
 *
 *      Copyright (c) Andras Zsoter 2023. All rights reserved.
 */

#ifndef PPP_INTERFACE_H_
#define PPP_INTERFACE_H_

#ifdef __cplusplus
extern "C" {
#endif

#include <network_config.h>
#if defined(NETWORK_PPP_SUPPORTED)
#include <network.h>

extern void PPPInterfaceInit(network_interface_t *net);
extern void PPPInterfaceDeinitialize(network_interface_t  *net);

#endif /* NETWORK_PPP_SUPPORTED */

#ifdef __cplusplus
}
#endif

#endif /* PPP_INTERFACE_H_ */
