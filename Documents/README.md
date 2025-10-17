# Formal protocol specifications for the protocols I have created

Since these (unlike the various Internet protocols in this repo) are not standard, just something made up by me, they need some sort of specification what was implemented.

One is for the [Packetized Communication Protocol](./Packetized_Communication_Protocol.md) that can be transmitted through virtually any communication channel.

The other one is for [Transporting Data Using Datagrams](./TransportUsingDatagrams.md), which is a simple Internet protocol for transporting chunks of data using a series of datagrams (intended to be a wrapper for transporting the Packetized protocol mentioned in the other document via some sort of network device, e.g. using UDP packets, although something like raw Ethernet frames would work too).
