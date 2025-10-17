# A Transport Protocol based on Datagrams
  
  A fairly simplistic transport protocol based on sending small (as in fit inside one Ethernet frame) datagrams between machines.
  It is intended to be simple so that it can be implemented fairly trivially even on systems that don't have a lot of resources.
  It was mainly intended to transport 'packets' of the communication protocol I was working on over a network, but it can be used for anything where chunks of data need to be sent from one machine to another.
  It is documented in detail [elsewhere](../../../Documents/TransportUsingDatagrams.md).

  The protocol was intended to be usable on systems where there is very little else to support it. As such it allows discovery of devices by broadcastings (on IPv4) or multicasing (to the IPv4 all nodes link local address) a request that devices who are willing to communicate can answer. After that there is a negotiation after which the two sides become connected (until one of them hangs up or reboots).

  The main intended use case was that an application on a PC can find the devices on the local network and it can then connect to one (possibly based on a user's action) and control the device to perform some operations on it, or gather data or whatever.

  It is also possible to connect to a remote device (not on the local network) if its IP address is known if the datagrams are transported inside UDP packets.
  In theory they could be sent packaged only in 'raw' Ethernet in which case they really would need to be local.

