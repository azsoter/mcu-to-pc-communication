# IPv4 Networking

The functions that process an IPv4 packet, also functions for dealing with ARP since it is needed for IPv4.

Also support code to automatically assign an IPv4 addresses either a link local one or using DHCP.

While a link-local address can be assigned using APIPA, the address most likely will not work unless talking to another machine with a similar address.

IPv4 implementation is very straight forward and I had plenty of experience with it so it was a low risk option to implement first.

Because of the added complexity to support both IPv4 and IPv6 it would have been easier to just do only one, but IPv4 is going to be phased out eventually and IPv6 is not yet supported by a lot of software out there, so for now dual stack it is.

