# The Packetize Communication Protocol

This was the protocol that was the reson behind the entire library, although the network code which was originally only meant to transport this protocol has gotten big enough to be useful on its own right.

I have designed the Packetized Protocol to be able to do almost anything I could think of I may need talking to an embedded system.
It can -- at least in theory -- use almost anything as a physical channel that can send and receive a series of bytes between two machines or two microcontrollers.
While it is more elaborate than one typically would do in most embedded systems

It can send scripts to the device and run them, process their output. Handle print output coming from the device, send and receive binary data blobs, etc. all through the same physical channel.

It is quite suitable for any number of taks such as controlling the device from a PC or just monitoring its output.

Since it is not an existing standard protocol it does require some custom software even on a PC that understands the Packetized Commnunication Protocol (there is a library in C# and a console application that does that).

The protocol is documented in more detail elsewhere __<ins>link missing</ins>__, so I am not going to repeat that here.

Of course having TCP/IP does allow the use of more standard protocols such as HTTP to send and recieve data but not all embedded systems have a network connection and even if they do something like HTTP may not always be the best or most efficient solution to talk to the device.