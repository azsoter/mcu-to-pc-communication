/*
* Copyright (c) 2015-2024 Andras Zsoter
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
#include <forth_config.h>
#include <debug_reg.h>
#include <string.h>
#include <network_config.h>
#include <os_sys.h>
#include <system_time.h>
#include <printing.h>
#include <forth.h>
#include <forth_internal.h>
#include <forth_os.h>

#if defined(NETWORK_TCP_SUPPORTED)
#include <tcp.h>
#include <tcp_internals.h>
#endif

#if defined(NETWORK_IPV4_SUPPORTED) || defined(NETWORK_IPV6_SUPPORTED)
#include <network.h>
#include <net_interface.h>
#include <network_interfaces.h>
#include <net_utils.h>
#endif

#if defined(CONFIG_INCLUDE_OUTGOING_PING)
#include <ping.h>
#endif

#if defined(NETWORK_PPP_SUPPORTED)
#include <ppp.h>
#endif

#if defined(SYSLOG_SUPPORT)
#include <syslog.h>
#include <syslog_internal.h>
#endif

#if defined(NETWORK_DNS_SUPPORT)
#include <dns_internal.h>
#include <dns.h>
#endif

// .hello ( -- )
void forth_dot_hello(forth_runtime_context_t *rctx)
{
	int res;
	char *hw = "Hello World!\r\n";
	res = rctx->write_string(rctx, hw, strlen(hw));

	if (0 > res)
	{
		forth_THROW(rctx, -57);
	}
}

#if defined(FORTH_INCLUDE_MS)
void forth_ms(struct forth_runtime_context *rctx)
{
	forth_cell_t dly_ms = forth_POP(rctx);
	OS_SYS_MS_SLEEP(dly_ms);
}
#endif

#if defined(NETWORK_IPV4_SUPPORTED) || defined(NETWORK_IPV6_SUPPORTED)
static void index_to_interface(forth_runtime_context_t *rctx)
{
	forth_cell_t ix = forth_POP(rctx);
	forth_cell_t i;

	for (i = 0; i <= ix; i++)
	{
		if (0 == NetworkInterfaces[i]) // End of the list.
		{
			forth_THROW(rctx, -21);
		}

		if (i == ix)
		{
			forth_PUSH(rctx, (forth_cell_t)NetworkInterfaces[ix]);
			return;
		}
	}
	forth_THROW(rctx, -21);
}
#endif

#if defined(NETWORK_IPV4_SUPPORTED)
// ( ix -- ipv4 )
void forth_get_ip_address_from_interface(forth_runtime_context_t *rctx)
{
	network_interface_t *net;

	index_to_interface(rctx);
	net = (network_interface_t *)forth_POP(rctx);

	forth_PUSH(rctx, (forth_cell_t)(net->net_my_ip_addr));
}

// MY-IPV4-ADDRESS ( -- ipv4-addr )
void forth_my_ipv4_address(forth_runtime_context_t *rctx)
{
	//forth_PUSH(rctx, (forth_cell_t)(Ethernet0.net_my_ip_addr));
	forth_PUSH(rctx, 0);
	forth_get_ip_address_from_interface(rctx);
}

// .IPV4-ADDRESS ( ipv4-addr -- )
void forth_print_ipv4_address(forth_runtime_context_t *rctx)
{
	forth_cell_t ip_addr = forth_POP(rctx);
	forth_cell_t base = rctx->base;

	rctx->base = 10;
	forth_less_hash(rctx);					// <#
	forth_PUSH(rctx, (ip_addr & 0xFF));
	forth_PUSH(rctx, 0);

	forth_hash_s(rctx);						// #S
	forth_PUSH(rctx, '.');
	forth_hold(rctx);
	ip_addr >>= 8;

	rctx->sp[1] = (ip_addr & 0xFF);

	forth_hash_s(rctx);						// #S
	forth_PUSH(rctx, '.');
	forth_hold(rctx);
	ip_addr >>= 8;

	rctx->sp[1] = (ip_addr & 0xFF);

	forth_hash_s(rctx);						// #S
	forth_PUSH(rctx, '.');
	forth_hold(rctx);
	ip_addr >>= 8;

	rctx->sp[1] = (ip_addr & 0xFF);

	forth_hash_s(rctx);						// #S


	forth_hash_greater(rctx);				// #>
	forth_type(rctx);
	rctx->base = base;
}
#endif

#if defined(NETWORK_IPV6_SUPPORTED)
// ( net -- IPv6-link-local-address )
void forth_ipv6_ll_address(forth_runtime_context_t *rctx)
{
	network_interface_t *net = (network_interface_t *)forth_POP(rctx);
	if (0 == net)
	{
		forth_THROW(rctx, -21);
	}

	forth_PUSH(rctx, net->net_my_link_local_ip6_address.dwords[3]);
	forth_PUSH(rctx, net->net_my_link_local_ip6_address.dwords[2]);
	forth_PUSH(rctx, net->net_my_link_local_ip6_address.dwords[1]);
	forth_PUSH(rctx, net->net_my_link_local_ip6_address.dwords[0]);
}

// MY-IPV6-LL-ADDRESS ( -- addrh addrm2 addrm1 addrl )
void forth_my_ipv6_link_local_address(forth_runtime_context_t *rctx)
{
	forth_PUSH(rctx, 0);
	index_to_interface(rctx);
	forth_ipv6_ll_address(rctx);
}

#if !defined(IPV6_LINK_LOCAL_ONLY)
// ( net -- IPv6-address-from-SLAAC )
void forth_ipv6_slaac_address(forth_runtime_context_t *rctx)
{
	network_interface_t *net = (network_interface_t *)forth_POP(rctx);
	if (0 == net)
	{
		forth_THROW(rctx, -21);
	}

	if (!net->net_ipv6_gateway.ipv6_slaac_address_ready)
	{
		forth_THROW(rctx, -21);
	}

	forth_PUSH(rctx, net->net_ipv6_gateway.my_ipv6_slaac_address.dwords[3]);
	forth_PUSH(rctx, net->net_ipv6_gateway.my_ipv6_slaac_address.dwords[2]);
	forth_PUSH(rctx, net->net_ipv6_gateway.my_ipv6_slaac_address.dwords[1]);
	forth_PUSH(rctx, net->net_ipv6_gateway.my_ipv6_slaac_address.dwords[0]);
}

// MY-IPV6-SLAAC-ADDRESS ( -- addrh addrm2 addrm1 addrl )
void forth_my_ipv6_SLAAC_address(forth_runtime_context_t *rctx)
{
	forth_PUSH(rctx, 0);
	index_to_interface(rctx);
	forth_ipv6_slaac_address(rctx);
}
#else
// Placeholder dummy version that always fails.
void forth_my_ipv6_SLAAC_address(forth_runtime_context_t *rctx)
{
		forth_THROW(rctx, -21);
}
#endif

// .IPV6-ADDRESS  ( addrh addrm2 addrm1 addrl -- )
void forth_print_ipv6_address(forth_runtime_context_t *rctx)
{
	ip6_address_t ip;
	char buffer[64];
	int len;
	ip.dwords[0] = forth_POP(rctx);
	ip.dwords[1] = forth_POP(rctx);
	ip.dwords[2] = forth_POP(rctx);
	ip.dwords[3] = forth_POP(rctx);
	len = strlen(format_ip6_address(&ip, buffer));
	forth_PUSH(rctx, (forth_cell_t)buffer);
	forth_PUSH(rctx, len);
	forth_type(rctx);
}

#endif // NETWORK_IPV6_SUPPORTED

#if defined(NETWORK_IPV4_SUPPORTED) || defined(NETWORK_IPV6_SUPPORTED)
// .NETWORK-INTERFACE ( net-if -- )
void forth_print_network_interface(forth_runtime_context_t *rctx)
{
	network_interface_t *net = (network_interface_t *)forth_POP(rctx);
	forth_cell_t base = rctx->base;
	int i;

	if (0 == net)
	{
		forth_THROW(rctx, -21);
	}

	forth_TYPE0(rctx, net->net_name); forth_EMIT(rctx, ':'); forth_space(rctx);

	forth_PUSH(rctx, net->net_mtu); forth_TYPE0(rctx, "MTU "); forth_udot(rctx); forth_cr(rctx);

#if defined(NETWORK_ETHERNET_SUPPORTED)
	if (NetIF_Ethernet == net->interface_type)
	{
		rctx->base = 16;
		forth_less_hash(rctx);					// <#

		for (i = 0; i < 6; i++)
		{
			forth_PUSH(rctx, (forth_cell_t)(net->net_my_hw_addr.bytes[5 - i]));
			forth_PUSH(rctx, 0);
			forth_hash(rctx); forth_hash(rctx);
			if (i != 5)
			{
				forth_PUSH(rctx, ':'); forth_hold(rctx);
				forth_2drop(rctx);
			}
		}

		forth_hash_greater(rctx);				// #>

		rctx->base = 10;
		forth_TYPE0(rctx, "MAC Address: "); forth_type(rctx); forth_cr(rctx);
	}
#endif

#if defined(NETWORK_IPV4_SUPPORTED)
	if (net->net_is_ready)
	{
		forth_PUSH(rctx, net->net_my_ip_addr); forth_TYPE0(rctx, "My IP Address:\t"); forth_print_ipv4_address(rctx); forth_cr(rctx);
		forth_PUSH(rctx, net->net_gateway); forth_TYPE0(rctx, "Gateway:\t"); forth_print_ipv4_address(rctx); forth_cr(rctx);
		forth_PUSH(rctx, net->net_netmask); forth_TYPE0(rctx, "Netmask:\t"); forth_print_ipv4_address(rctx); forth_cr(rctx);
	}
#endif

#if defined(NETWORK_IPV6_SUPPORTED)
	if (net->net_is_ipv6_ready)
	{
		forth_PUSH(rctx, (forth_cell_t)net);
		forth_ipv6_ll_address(rctx);
		forth_TYPE0(rctx, "IPv6 Link-local address:\t"); forth_print_ipv6_address(rctx);; forth_cr(rctx);
	}

	if (net->net_ipv6_gateway.is_valid)
	{
		forth_PUSH(rctx, net->net_ipv6_gateway.router_ip_address.dwords[3]);
		forth_PUSH(rctx, net->net_ipv6_gateway.router_ip_address.dwords[2]);
		forth_PUSH(rctx, net->net_ipv6_gateway.router_ip_address.dwords[1]);
		forth_PUSH(rctx, net->net_ipv6_gateway.router_ip_address.dwords[0]);
		forth_TYPE0(rctx, "IPv6 router address:\t\t"); forth_print_ipv6_address(rctx); // forth_cr(rctx);
		forth_PUSH(rctx, net->net_ipv6_gateway.router_lifetime); forth_TYPE0(rctx, "\tLifetime = "); forth_udot(rctx); forth_cr(rctx);
	}

	if (net->net_ipv6_gateway.ipv6_slaac_address_ready)
	{
		forth_PUSH(rctx, (forth_cell_t)net);
		forth_ipv6_slaac_address(rctx);
		forth_TYPE0(rctx, "IPv6 address (SLAAC):\t\t"); forth_print_ipv6_address(rctx);; forth_cr(rctx);
	}
#endif
	rctx->base = base;
}

// .NETWORKS ( -- )
void forth_print_networks(forth_runtime_context_t *rctx)
{
	forth_cell_t i;
	for (i = 0; 0 != NetworkInterfaces[i]; i++)
	{
		forth_cr(rctx);
		forth_PUSH(rctx, (forth_cell_t)(NetworkInterfaces[i]));
		forth_print_network_interface(rctx);
	}
}

#if 0
// IPv4->IPv6 ( ipv4 -- ipv6 )
void forth_ipv4_to_ipv6(forth_runtime_context_t *rctx)
{
	uint32_t ipv4 = (uint32_t)forth_POP(rctx);
	ipv4 = htonl(ipv4);
	forth_PUSH(rctx, ipv4);
	forth_PUSH(rctx, IPV4_INSIDE_IPV6_2);
	forth_PUSH(rctx, IPV4_INSIDE_IPV6_1);
	forth_PUSH(rctx, IPV4_INSIDE_IPV6_0);
}
#endif

void forth_PUSH_IP(forth_runtime_context_t *ctx, ip_address_t *ip)
{
#if defined(NETWORK_IPV6_SUPPORTED)
	forth_PUSH(ctx, ip->dwords[3]);
	forth_PUSH(ctx, ip->dwords[2]);
	forth_PUSH(ctx, ip->dwords[1]);
	forth_PUSH(ctx, ip->dwords[0]);
#else
	forth_PUSH(ctx, htonl(*ip));
	forth_PUSH(ctx, IPV4_INSIDE_IPV6_2);
	forth_PUSH(ctx, IPV4_INSIDE_IPV6_1);
	forth_PUSH(ctx, IPV4_INSIDE_IPV6_0);
#endif

}

// STR>IP ( c-addr len -- ip[4] )
void forth_str_to_ip(forth_runtime_context_t *ctx)
{
	char *addr;
	forth_cell_t len;
	ip_address_t ip;
	len = forth_POP(ctx);
	addr = (char *)(forth_POP(ctx));
	int res;

	if (0 == len)
	{
		forth_THROW(ctx, -16);
	}

	if (0 == len)
	{
		forth_THROW(ctx, -9);
	}

	res = string_to_ip(&ip, addr, (size_t)len);

	if (0 != res)
	{
		forth_THROW(ctx, FORTH_EXCEPTION_OPERATION_FAILED);
	}

	forth_PUSH_IP(ctx, &ip);
}

void forth_POP_IP(forth_runtime_context_t *ctx, ip_address_t *ip)
{
#if defined(NETWORK_IPV6_SUPPORTED)
	ip->dwords[0] = forth_POP(ctx);
	ip->dwords[1] = forth_POP(ctx);
	ip->dwords[2] = forth_POP(ctx);
	ip->dwords[3] = forth_POP(ctx);
#else
	forth_drop(ctx);
	forth_drop(ctx);
	forth_drop(ctx);
	*ip = forth_POP(ctx);
#endif
}

// .IP-ADDRESS  ( ip-addr[4] -- )
void forth_print_ip_address(forth_runtime_context_t *ctx)
{
	ip6_address_t ip;
	char buffer[64];
	int len;
	forth_POP_IP(ctx, &ip);
	len = strlen(format_ip_address(&ip, buffer));
	forth_PUSH(ctx, (forth_cell_t)buffer);
	forth_PUSH(ctx, len);
	forth_type(ctx);
}

#if defined(CONFIG_INCLUDE_OUTGOING_PING)
// ping-once ( ip-addr[4] seq_no timeout_ms -- RTT )
void forth_ping_once(forth_runtime_context_t *ctx)
{
	int32_t res;
	uint32_t timeout_ms;
	uint16_t seq_no;
	ip_address_t ip;

	timeout_ms = forth_POP(ctx);
	timeout_ms = (0 == timeout_ms) ? 1 : timeout_ms;
	timeout_ms = (60000 < timeout_ms) ? 60000 : timeout_ms;
	seq_no = (uint16_t)forth_POP(ctx);
	seq_no = (0 == seq_no) ? 1 : seq_no;

	forth_POP_IP(ctx, &ip);
	res = ping(&ip, seq_no, timeout_ms);
	forth_PUSH(ctx, res);
	//forth_dot(ctx);
}

// ping ( ip-addr[4] -- )
void forth_ping(forth_runtime_context_t *ctx)
{
	uint16_t i;
	ip_address_t ip;
	forth_cell_t base = ctx->base;

	forth_POP_IP(ctx, &ip);
	ctx->base = 10;
	forth_cr(ctx);

	for (i = 0; i < 16; i++)
	{
		forth_TYPE0(ctx, "Pinging ");
		forth_PUSH_IP(ctx, &ip);
		forth_print_ip_address(ctx);
		forth_PUSH_IP(ctx, &ip);
		forth_PUSH(ctx, i);
		forth_TYPE0(ctx, " icmp_seq = ");
		forth_dup(ctx);
		forth_udot(ctx);
		forth_PUSH(ctx, 10000);
		forth_ping_once(ctx);
		if (0 > (forth_scell_t)(ctx->sp[0]))
		{
			forth_drop(ctx);
			forth_TYPE0(ctx," failed.");
		}
		else
		{
			forth_TYPE0(ctx," round trip time = ");

			forth_less_hash(ctx);					// <#
			forth_PUSH(ctx, 0);						// 0
			forth_hash(ctx);						// #
			forth_hash(ctx);						// #
			forth_hash(ctx);						// #
			forth_PUSH(ctx, '.');					// [CHAR] .
			forth_hold(ctx);						// HOLD
			forth_hash_s(ctx);						// #S
			forth_hash_greater(ctx);				// #>
			forth_type(ctx);
			forth_TYPE0(ctx," ms");
		}
		forth_cr(ctx);
		OS_SYS_MS_SLEEP(1000);
#if 1
		if (0 != ctx->key_q)
		{

			while (0 < ctx->key_q(ctx))
			{
				(void)(ctx->key(ctx));	// Discard characters, this should work with telnet.
			}
		}
#endif
		if (ctx->user_break) // Used has pressed break.
		{
			ctx->user_break = 0; 	// Delete the indicator.
			forth_THROW(ctx, -28);  // User interrupt.
		}

	}

	ctx->base = base;
}
#endif

#endif //  defined(NETWORK_IPV4_SUPPORTED) || defined(NETWORK_IPV6_SUPPORTED)

#if defined(NETWORK_TCP_SUPPORTED)
// SHOW-TCP-SOCKETS ( -- )
void forth_show_tcp_sockets(forth_runtime_context_t *ctx)
{
	tcp_connection_t *con;
	int i;
	char buffer[80];

	for (i = 0; i < MAX_NUMBER_OF_TCP_CONNECTIONS; i++)
	{
		con = &tcp_connections[i];

		forth_TYPE0(ctx,"TCP Socket #"); forth_PUSH(ctx, i); forth_udot(ctx);
		forth_space(ctx); forth_TYPE0(ctx, tcp_get_state_name(con->state)); forth_space(ctx);

		if (con->in_use)
		{
			forth_TYPE0(ctx, "in use ");
			forth_EMIT(ctx, con->newly_established ? 'N' : 'n');
			forth_EMIT(ctx, con->incoming ? 'I' : 'i');
#if defined(TCP_KEEPALIVE)
			forth_EMIT(ctx, con->keep_alive ? 'K' : 'k');
#endif
			forth_EMIT(ctx, con->linger ? 'L' : 'l');
			forth_EMIT(ctx, con->connection_reset ? 'R' : 'r');
			forth_EMIT(ctx, con->user_close ? 'C' : 'c');
			forth_EMIT(ctx, con->shutdown_transmitter ? 'S' : 's');
			forth_cr(ctx);

			forth_TYPE0(ctx,"Us:  ");

			if (con->connection_details.is_ipv6)
			{
				forth_EMIT(ctx, '[');
				forth_TYPE0(ctx, format_ip6_address(&(con->connection_details.our_ip), buffer));
				forth_EMIT(ctx, ']');
			}
			else
			{
				forth_TYPE0(ctx, format_ip4_address(ntohl(con->connection_details.our_ip.dwords[3]), buffer));
			}

			forth_EMIT(ctx,':'); forth_PUSH(ctx,con->connection_details.our_port); forth_udot(ctx); forth_cr(ctx);

			forth_TYPE0(ctx,"Peer:");

			if (con->connection_details.is_ipv6)
			{
				forth_EMIT(ctx, '[');
				forth_TYPE0(ctx, format_ip6_address(&(con->connection_details.peer_ip), buffer));
				forth_EMIT(ctx, ']');
			}
			else
			{
				forth_TYPE0(ctx, format_ip4_address(ntohl(con->connection_details.peer_ip.dwords[3]), buffer));
			}

			forth_EMIT(ctx,':'); forth_PUSH(ctx,con->connection_details.peer_port); forth_udot(ctx); forth_cr(ctx);

			forth_TYPE0(ctx,"timeout timer: "); forth_PUSH(ctx, con->timeout_timer_ms); forth_udot(ctx);  forth_TYPE0(ctx,"ms"); forth_cr(ctx);
			forth_TYPE0(ctx,"retransmit timer: "); forth_PUSH(ctx, con->retransmit_timer_ms); forth_udot(ctx);  forth_TYPE0(ctx,"ms"); forth_cr(ctx);
			forth_TYPE0(ctx,"retransmit count: "); forth_PUSH(ctx, con->retransmit_count); forth_udot(ctx); forth_cr(ctx);
			forth_TYPE0(ctx,"last transmit: "); forth_PUSH(ctx, con->last_data_transmit_time_ms); forth_udot(ctx);  forth_TYPE0(ctx,"ms"); forth_cr(ctx);
#if defined(TCP_KEEPALIVE)
			forth_TYPE0(ctx,"keepalive idle:     "); forth_PUSH(ctx, con->keepalive_idle); forth_udot(ctx);  forth_TYPE0(ctx,"s"); forth_cr(ctx);
			forth_TYPE0(ctx,"keepalive interval: "); forth_PUSH(ctx, con->keepalive_interval); forth_udot(ctx);  forth_TYPE0(ctx,"s"); forth_cr(ctx);
			forth_TYPE0(ctx,"keepalive retries:  "); forth_PUSH(ctx, con->keepalive_retries); forth_udot(ctx);  forth_cr(ctx);
#endif
			forth_TYPE0(ctx,"Input bytes:        "); forth_PUSH(ctx, con->input_bytes_in_buffer); forth_udot(ctx);  forth_cr(ctx);
			forth_TYPE0(ctx,"Output bytes:       "); forth_PUSH(ctx, con->output_bytes_in_buffer); forth_udot(ctx);  forth_cr(ctx);
			forth_TYPE0(ctx,"Bytes awaiting ACK: "); forth_PUSH(ctx, con->bytes_awaiting_ack); forth_udot(ctx);  forth_cr(ctx);
		}
		else
		{
			forth_TYPE0(ctx, "UNUSED ");
			forth_EMIT(ctx, con->newly_established ? 'N' : 'n');
			forth_cr(ctx);
		}
		forth_cr(ctx);

	}
}
#endif // NETWORK_TCP_SUPPORTED

// .SYS ( -- )
void forth_dot_sys(forth_runtime_context_t *rctx)
{
	forth_TYPE0(rctx, "Seamless Forth Scripting Engine");
	forth_cr(rctx);
	forth_TYPE0(rctx, "Version: ");
	forth_print_version(rctx);
	forth_cr(rctx);
}

// TIME@ ( -- t )
void forth_time_fetch(forth_runtime_context_t *rctx)
{
	OS_SYS_Time t = OS_SYS_GET_TIME_TICKS();
	forth_PUSH(rctx, t);
}

// get-system-time ( -- d )
void forth_get_system_time(forth_runtime_context_t *rctx)
{
	forth_DPUSH(rctx, get_system_time());
}

// set-system-time ( d -- )
void forth_set_system_time(forth_runtime_context_t *rctx)
{
	set_system_time(forth_DPOP(rctx));
}

// print-time ( d -- )
void forth_print_time(forth_runtime_context_t *rctx)
{
	forth_cell_t here;
	forth_dcell_t time;

	time = forth_DPOP(rctx);
	forth_here(rctx);
	here = forth_POP(rctx);
	forth_TYPE0(rctx, format_time((system_time_t)time, (char *)here));
	forth_space(rctx);
}

#if defined(INCLUDE_RTC)
// get-rtc-time ( -- d )
void forth_get_rtc_time(forth_runtime_context_t *rctx)
{
	system_time_t rtc_time = get_rtc_time();

	if (-1 == rtc_time)
	{
		forth_THROW(rctx, FORTH_EXCEPTION_HARDWARE_IO_ERROR);
	}

	forth_DPUSH(rctx, (forth_dcell_t)rtc_time);
}

// set-rtc-time ( d -- )
void forth_set_rtc_time(forth_runtime_context_t *rctx)
{
	if (0 > set_rtc_time(forth_DPOP(rctx)))
	{
		forth_THROW(rctx, FORTH_EXCEPTION_HARDWARE_IO_ERROR);
	}
}

#if 0
// run-rtc-calibration-step ( -- )
void forth_rtc_calibration_step(forth_runtime_context_t *rctx)
{
	rtc_calibration_step();
}
#endif

#endif // INCLUDE_RTC



#if defined(CONFIG_INCLUDE_HTTPD)
#include <sp_httpd.h>

// set-http-output-html ( -- )
void forth_set_http_response_type_html(forth_runtime_context_t *rctx)
{
	if ((FORTH_FEATURE_SELECTOR_HTTPD == rctx->extra.selector) && (0 != rctx->extra.caller_context))
	{
		PUTS("Setting response type to HTML\r\n");
		httpd_set_content_type_html((httpd_state_t *)(rctx->extra.caller_context));
	}
	else
	{
		forth_THROW(rctx, -21); // unsupported operation
	}
}

// set-http-output-txt ( -- )
void forth_set_http_response_type_txt(forth_runtime_context_t *rctx)
{
	//PRINTF("selector = %u caller = %p\r\n", rctx->extra.selector, rctx->extra.caller_context);
	if ((FORTH_FEATURE_SELECTOR_HTTPD == rctx->extra.selector) && (0 != rctx->extra.caller_context))
	{
		PUTS("Setting response type to TXT\r\n");
		httpd_set_content_type_plaintext((httpd_state_t *)(rctx->extra.caller_context));
	}
	else
	{
		forth_THROW(rctx, -21); // unsupported operation
	}
}

// http-get-form-value ( name name_len -- value value_len 0 | name name_len ior )
// It is used to retrieve values of various inputs on forms.
// It returns an ior suitable to be fed to THROW, to check if the operation was successful.
// The error value is -32 "	invalid name argument".
// If there was an error the original parameters remain on the stack.
// http-get-form-value ( name len -- name len -32 | res len 0 )
void forth_http_get_form_value(forth_runtime_context_t *rctx)
{
	const char *result;
	if ((FORTH_FEATURE_SELECTOR_HTTPD == rctx->extra.selector) && (0 != rctx->extra.caller_context))
	{
		result = http_find_form_item((httpd_state_t *)(rctx->extra.caller_context), (const char *)(rctx->sp[1]), (unsigned int)(rctx->sp[0]));
		if (0 == result)
		{
			forth_PUSH(rctx, -32);
		}
		else
		{
			rctx->sp[1] = (forth_cell_t)result;
			rctx->sp[0] = (forth_cell_t)strlen(result);
			forth_PUSH(rctx, 0);
		}
	}
	else
	{
		forth_THROW(rctx, -21); // unsupported operation
	}
}

// http-method@ ( -- method )
void forth_http_get_method(forth_runtime_context_t *rctx)
{
	forth_cell_t t;
	if ((FORTH_FEATURE_SELECTOR_HTTPD == rctx->extra.selector) && (0 != rctx->extra.caller_context))
	{
		t = ((httpd_state_t *)(rctx->extra.caller_context))->verb;
		forth_PUSH(rctx, t);
	}
	else
	{
		forth_THROW(rctx, -21); // unsupported operation
	}
}
#endif

#define DEBUG_REG_COUNT 4
uint32_t debug_dbg[DEBUG_REG_COUNT];

int set_debug_reg(unsigned int ix, uint32_t value)
{
	if (DEBUG_REG_COUNT > ix)
	{
		debug_dbg[ix] = value;
		return 0;
	}
	return -1;
}

uint32_t get_debug_reg(unsigned int ix)
{
	if (DEBUG_REG_COUNT > ix)
	{
		return debug_dbg[ix];
	}
	return ~(uint32_t)0;
}

void forth_print_debug_reg(forth_runtime_context_t *ctx, forth_cell_t ix)
{
	forth_PUSH(ctx, get_debug_reg(ix));
	forth_PUSH(ctx, ix);
	forth_TYPE0(ctx, "DBG");
	forth_udot(ctx);
	forth_TYPE0(ctx, "\t= ");
	forth_hdot(ctx);
	forth_cr(ctx);
}

void forth_print_debug_regs(forth_runtime_context_t *ctx)
{
	forth_cell_t i;
	for (i = 0; i < DEBUG_REG_COUNT; i++)
	{
		forth_print_debug_reg(ctx, i);
	}
}

#if defined(SYSLOG_SUPPORT)
// SYSLOG ( c-addr count priority -- )
void forth_syslog(forth_runtime_context_t *ctx)
{
	buffer_header_t *mb;
	forth_cell_t priority = forth_POP(ctx);
	forth_cell_t count = forth_POP(ctx);
	const char *str = (const char *)forth_POP(ctx);

	if (0 == count)
	{
		return; // Message has zero length, there is nothing to do.
	}

	if (count> 1024)
	{
		count = 1024;
	}

	mb = GetPooledBuffer(OS_SYS_TIMEOUT_FOREVER);

	if (0 == mb)
	{
		// Failed to grab a buffer (this should not happen in real life).
		forth_THROW(ctx, -9); // invalid memory address.
	}

	memcpy(mb->buffer, str, count);
	mb->buffer[count] = 0;

	syslog((0xFF & priority), "%s", mb->buffer);

	ReleasePooledBuffer(mb, OS_SYS_TIMEOUT_FOREVER);
}

// SET-SYSLOG-COLLECTOR ( ip[4] -- )
void forth_set_syslog_collector(forth_runtime_context_t *ctx)
{
	ip_address_t ip;
	forth_POP_IP(ctx, &ip);
	syslog_collector_address = ip;
}
#endif

#if defined(NETWORK_DNS_SUPPORT)
// LIST-NAMESERVERS ( -- )
void forth_list_nameservers(forth_runtime_context_t *ctx)
{
	dns_server_entry_t entry;
	int i;

	forth_cr(ctx);

	for (i = 0; i < NETWORK_MAX_DNS_SERVERS; i++)
	{
		if (0 == retrieve_dns_server_by_index(i, &entry))
		{
			forth_TYPE0(ctx, format_ip_address(&(entry.ip), ctx->num_buff)); forth_EMIT(ctx, '\t');
			forth_DOT(ctx, 10, entry.life_start); forth_EMIT(ctx, '\t');
			forth_DOT(ctx, 10, entry.lifetime); forth_EMIT(ctx, '\t');
			forth_HDOT(ctx, entry.owner); forth_EMIT(ctx, '\t');
			if (0 != entry.net)
			{
				forth_TYPE0(ctx, entry.net->net_name);
			}
			forth_cr(ctx);
		}
	}
}
#endif

#if defined(NETWORK_MDNS_SUPPORT)
// SET-HOSTNAME ( c-addr len -- )
void forth_set_hostname(forth_runtime_context_t *ctx)
{
	int res;
	forth_cell_t len = forth_POP(ctx);
	forth_cell_t name = forth_POP(ctx);
	res = mdns_set_our_hostname((const uint8_t *)name, len);
	if (0 > res)
	{
		forth_THROW(ctx, FORTH_EXCEPTION_OPERATION_FAILED);
	}
}
#endif


#if defined(NETWORK_PPP_SUPPORTED)
// We automatically log into the peer if the peer requests authentication.
// If we also want the peer to authenticate depends on settings.

// PPP-REQUIRE-PAP ( -- )
// PPP should request the peer to authenticate using using PAP.
void forth_ppp_require_pap(forth_runtime_context_t *rctx)
{
	PPP_State.we_require_authentication = PPP_PROTOCOL_PAP;
}

// PPP-REQUIRE-CHAP ( -- )
// PPP should request the peer to authenticate using using PAP.
void forth_ppp_require_chap(forth_runtime_context_t *rctx)
{
	PPP_State.we_require_authentication = PPP_PROTOCOL_CHAP;
}

// PPP-NOAUTH ( -- )
// PPP should not require the peer to authenticate.
void forth_ppp_noauth(forth_runtime_context_t *rctx)
{
	PPP_State.we_require_authentication = 0;
}

// PPP-CHAP-REAUTH-PERIOD@@ ( -- timeout-in-ms )
// Read the CHAP re-authentication timeout (in milliseconds, 0 means no reauthentication).
void forth_ppp_chap_reauthentication_period_read(forth_runtime_context_t *rctx)
{
	forth_PUSH(rctx, (forth_cell_t)PPP_State.chap_reauthentication_period_ms);
}

// PPP-CHAP-REAUTH-PERIOD@! ( timeout-in-ms -- )
// Set the CHAP re-authentication timeout (in milliseconds, 0 means no reauthentication).
void forth_ppp_chap_reauthentication_period_set(forth_runtime_context_t *rctx)
{
	PPP_State.chap_reauthentication_period_ms = forth_POP(rctx);
}
#endif

const forth_vocabulary_entry_t forth_wl_os[] =
{
DEF_FORTH_WORD(".SYS",  0, forth_dot_sys,      	 "( -- )"),
DEF_FORTH_WORD("TIME@", 0, forth_time_fetch, "( -- time )"),
DEF_FORTH_WORD("GET-SYSTEM-TIME", 0, forth_get_system_time, "( -- time_d )"),
DEF_FORTH_WORD("SET-SYSTEM-TIME", 0, forth_set_system_time, "( time_d -- )"),

#if defined(INCLUDE_RTC)
DEF_FORTH_WORD("GET-RTC-TIME", 0, forth_get_rtc_time, "( -- time_d )"),
DEF_FORTH_WORD("SET-RTC-TIME", 0, forth_set_rtc_time, "( time_d -- )"),
// DEF_FORTH_WORD("RUN-RTC-CALIBRATION-STEP", 0, forth_rtc_calibration_step, "( -- )"),
#endif

DEF_FORTH_WORD("PRINT-TIME", 0, forth_print_time, "( time_d -- )"),

#if defined(SYSLOG_SUPPORT)
DEF_FORTH_WORD("SYSLOG", 				0, forth_syslog,				"( c-addr count priority -- )" ),
DEF_FORTH_WORD("SET-SYSLOG-COLLECTOR",	0, forth_set_syslog_collector,  "( ip[4] -- )"),
#endif

#if defined(NETWORK_DNS_SUPPORT)
DEF_FORTH_WORD("LIST-NAMESERVERS", 0, forth_list_nameservers, "( -- )" ),
#endif

#if defined(NETWORK_MDNS_SUPPORT)
DEF_FORTH_WORD("SET-HOSTNAME", 0, forth_set_hostname, "( c-addr len -- )" ),
#endif

#if defined(NETWORK_IPV4_SUPPORTED)
DEF_FORTH_WORD("MY-IPV4-ADDRESS",  0, forth_my_ipv4_address,      	 "( -- ipv4-addr )"),
DEF_FORTH_WORD(".IPV4-ADDRESS",    0, forth_print_ipv4_address,      "( ipv4-addr -- )"),
#endif

#if defined(NETWORK_IPV6_SUPPORTED)
DEF_FORTH_WORD("MY-IPV6-LL-ADDRESS",    0, forth_my_ipv6_link_local_address,	"( -- ipv6-addr[4] )"),
DEF_FORTH_WORD("MY-IPV6-SLAAC-ADDRESS", 0, forth_my_ipv6_SLAAC_address,			"( -- ipv6-addr[4] )"),
DEF_FORTH_WORD(".IPV6-ADDRESS",         0, forth_print_ipv6_address,			"( ipv6-addr[4] -- )"),
#endif

#if defined(NETWORK_IPV4_SUPPORTED) || defined(NETWORK_IPV6_SUPPORTED)
DEF_FORTH_WORD(".NETWORK-INTERFACE",    0, forth_print_network_interface,		"( net-if -- )"),
DEF_FORTH_WORD(".NETWORKS",    0, forth_print_networks,							"( -- )"),
DEF_FORTH_WORD("STR>IP",	   0, forth_str_to_ip, 								"( caddr len -- ip-addr[4] )"),
DEF_FORTH_WORD(".IP-ADDRESS",  0, forth_print_ip_address,						"( ip-addr[4] -- )"),
#if defined(CONFIG_INCLUDE_OUTGOING_PING)
DEF_FORTH_WORD("ping-once",    0, forth_ping_once, "( ip-addr[4] seq_no timeout_ms -- RTT[us] )"),
DEF_FORTH_WORD("ping",		   0, forth_ping,									"( ip-addr[4] -- )"),
#endif
#endif

#if defined(NETWORK_PPP_SUPPORTED)
DEF_FORTH_WORD("PPP-REQUIRE-PAP",    0, forth_ppp_require_pap,	"( -- ) Require the PPP peer to authenticate itself using PAP."),
DEF_FORTH_WORD("PPP-REQUIRE-CHAP",   0, forth_ppp_require_chap,	"( -- ) Require the PPP peer to authenticate itself using CHAP."),
DEF_FORTH_WORD("PPP-NOAUTH",         0, forth_ppp_noauth,	    "( -- ) Do not require the PPP peer to authenticate itself to us."),
DEF_FORTH_WORD("PPP-CHAP-REAUTH-PERIOD@", 0, forth_ppp_chap_reauthentication_period_read, "( -- timeout-in-ms ) Read the length of the CHAP re-authentication period."),
DEF_FORTH_WORD("PPP-CHAP-REAUTH-PERIOD!", 0, forth_ppp_chap_reauthentication_period_set,  "( timeout-in-ms -- ) Set the length of the CHAP re-authentication period."),
#endif

#if defined(NETWORK_TCP_SUPPORTED)
DEF_FORTH_WORD("SHOW-TCP-SOCKETS",    0, forth_show_tcp_sockets,	"( -- )"),
#endif

#if defined(FORTH_INCLUDE_MS)
DEF_FORTH_WORD("MS",  0, forth_ms,      	 "( ms -- )"),
#endif

#if defined(CONFIG_HAS_CLI)  && defined(CONFIG_CLI_FORTH)
DEF_FORTH_WORD("UPLOADED-SCRIPT",  0, forth_uploaded_script,      	 "( -- c-addr length )"),
#endif

#if defined(CONFIG_INCLUDE_HTTPD)
DEF_FORTH_WORD("set-http-output-html", 0, forth_set_http_response_type_html,   "( -- )"),
DEF_FORTH_WORD("set-http-output-txt",  0, forth_set_http_response_type_txt,   "( -- )"),
DEF_FORTH_WORD("http-get-form-value",  0, forth_http_get_form_value,   "( name len -- name len -32 | res len 0 )"),
DEF_FORTH_WORD("http-method@",         0, forth_http_get_method,   "( -- method )"),
#endif

DEF_FORTH_WORD(".hello", 0, forth_dot_hello,   "( -- )"), // This word is used for various test, so include it here.
DEF_FORTH_WORD("NETWORK_VERBOSE", FORTH_XT_FLAGS_ACTION_CONSTANT, &network_verbose, " ( -- addr )"),

DEF_FORTH_WORD(0, 0, 0, 0)
};

static int already_initialized = 0;
forth_cell_t forth_os_dictionary[FORTH_DICTIONARY_SIZE];


#if defined(FORTH_INCLUDE_BLOCKS)
forth_block_buffers_t forth_BLK_buffers;
#endif

int forth_os_init(void)
{
	if (already_initialized)
	{
		return 0;
	}

	if (0 != Forth_InitDictionary(forth_os_dictionary, sizeof(forth_os_dictionary)))
	{
#if defined(FORTH_INCLUDE_BLOCKS)
	memset(&forth_BLK_buffers, 0, sizeof(forth_BLK_buffers));
	forth_BLK_buffers.current_buffer_index = -1;
	forth_init_blocks();
#endif
		already_initialized = 1;
	}

	return 0;
}
