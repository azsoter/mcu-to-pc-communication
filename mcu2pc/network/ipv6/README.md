# IPv6 networking.

IPv6 can be used either in parallel with IPv4 (dual stack) or without it.
The code would have been a __lot less messy__ if only IPv6 was supported but so many existing programs still rely on IPv4 that it is not an option at this time.

Some effort has been exercised to hide at the higher level the fact that we we are using two different versions of IP but it is sometimes still exposed even in application code.

Also when I started working on this library I knew next to nothing about IPv6 and I did not even have access to an IPv6 router, so I only did very basic testing at that time using only link-local addresses. Later on I read through a lot more documentation on IPv6 networks, and gained access to routers that actually do IPv6 so I have finally managed add more support code and even do SLAAC.

The files in this folder implement the machinery needed to operate in an IPv6 environment, such as ICMPv6 which replaces most of what ICMP and ARP does in an IPv4 network.

IPv6 style link-local addresses (which unlike IPv4 link-local addresses actually do work) are supported, and they are mandatory.

Optionally a global address can be obtained using SLAAC.

DHCPv6 is currently not supported.

At the moment only one router is supported on an network interface, which may not be fully compliant as RFCs usually mention that an implementation should support 3.
Unfortunately I don't even have 3 routers, and 3 networks to connect them to so even if I tried to add support for them I would have no way to test it.

For a lot of use cases one router seems to be enough, so that is what was implemented.



