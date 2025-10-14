# IP Networking

A large portion of this library now consists of TCP/IP networking stuff, even though that wasn't the original goal when I started working on it.
TCP/IP network code got added to the library sort of by accident.
This happened during the COVID lockdown, when I was locked inside my apartment and somewhat bored, so things did get out of hand.

One question that came up was if I could use Ethernet as a physical device to for communication.

So I made up a protocol for transporting blobs of data over a series of datagrams that would fit into a standard Ethernet frame of 1500 bytes and it is simple enough to work on just about anything, including microcontrollers with modest resources.

At first even using bare Ethernet frames was considered as an option but soon it became obvious that it would not work
too well on Windows since various flavours of Windows severely restrict what can and cannot be sent over raw sockets.
But adding an IP and a UDP header isn't all that complicated so why not just use UDP? It is a perfectly valid protocol that
can be sent between machines, even routing equipment will support sending UDP traffic so machines communicating don't even
need to be close to each other.

At first approximation just wrapping data in UDP and processing incoming UDP traffic looked almost trivial, especially since I
have worked on low-level network code before, and it seemed like something that even microcontroller with modest resources can do.

The problem is that if you want to use a normal protocol you need things like an IP address and mapping IP addresses to MAC addresses. While you can pick an IP address in the link-local range int he world of IPv4 only machines using a similar address will be able to talk to you. So unless you want to manually configure an IP address on the embedded device (which is not really a good idea if your only usable interface to talk to it may the through the network) something like DHCP support is needed to be able to acquire one automatically.

At that point I had to implement the ability to use ARP to map IP addresses to MAC addresses, DHCP and of course the transport protocol on top of UDP that I wanted to use in the first place. This was all IPv4.

IPv6 can be simpler in a way if one sticks to link-local addressing, but I have never used it before. Also I soon realized that I probably would need SLAAC as well, but at that time I did not even have access to an IPv6 capable router, so I only added some basic IPv6 support to experiment with. While I have been working with low-level IPv4 stuff even professionally IPv6 was completely new to me. As it turns out IPv6 does require all sorts of elaborate machinery in ICMPv6 which is more complex and more organized than how IPv4 and related protocols were structured -- I added those years later when I had a chance to read through some more detailed description and had access to a functioning IPv6 router that does SLAAC.

While I was still relying mostly on IPv4, communication using datagrams for transport has worked -- although I am till this day still not satisfied with its performance -- and I could use UDP with very little code on the embedded device to communicate with the outside world.

The 'network stack' was mostly just a series a functions that process an incoming packet and generate a response to it, with prototypes that look like this:

__int process_XXX(network_packet_info_t *np, XXX_header_t *header, int length, uint8_t *output, int output_length)__

The first parameter is a pointer to an information structure that contains data already extracted from the Ethernet packet by lower level protocols, the address of the header for this particular protocol, the length of the remaining input data and the address and length of an output buffer where the response can be constructed.

They return either the number of bytes generated in the output, of a negative value if the processing has failed.

Thus e.g. the function that processes Ethernet packets will call something that processes an IP packet passing it the start of the IP header, the Ethernet has already recorded the source and destination MAC address in the structure mentioned above, so the if some higher level function needs to check it they do not need to locate it inside the Ethernet frame. In turn the IP processing will extract IP addresses and it will call things such as the functions that process UDP or ICMP. As the functions processing the higher level protocols return, and indicate that they have placed some data to the output area, each layer adds its own headers to create a response that is ultimately sent back to the IP/MAC address where the Ethernet frame we are processing has come from.

There was also some additional code to send out packets that we initiate (not as a response to another packet), but the just being able to send and receive UDP traffic was still a relatively trivial amount of code.

Then came the question if TCP can be implemented on top of this mechanism. I had previous experience working on implementing a functioning TCP on something severely resource restricted so trying to add a minimalistic TCP stack looked very doable, and I could get one running in a relatively short time. Of course it has limitations, and it is somewhat a question it it is even a fully compliant TCP implementation, but it works well enough to run a HTTP server, thus making it possible to control the device through a web interface. A minimalistic telnet server I wrote some years ago, that allows the user to access a command interpreter (live Forth) using a telnet client was also ported to run on it.

Of course a TCP requires some sort of API. While one can use UDP by accessing things one packet at a time TCP really needs a socket interface so more code had to be added to make it work, at that point I have also added UDP sockets, although I find it more convenient to keep using the 'raw' packet data -- it requires so little code and so little overhead, at the expense of not being particularly standard.
