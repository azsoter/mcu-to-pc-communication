# TCP/IP

The TCP implementation in this library is intended to be a functional and able to support a HTTP server / web interface as well as other TCP applications as needed.
It was not designed for performance and non-essential features have been ignored unless they had some benefit (such as timestamps and keep alive).

At first it was more of an exercise to try if I can even do it (during COVID lockdown I had a lot of time to burn).

I have worked on a minimalistic TCP implementation before so it was relatively easy to get the basics working, then I added things that I have found beneficial, such as time stamps and keep-alive.

Some supposedly mandatory features are NOT supported, e.g. there is no concept of urgent (OOB) data. The latter seems to be a rarely used and it is a somewhat obscure concept that is implemented inconsistently at best by TCP implementations out there. Simply treating incoming data marked as urgent as if it was just normal data seems to be OK for interacting with software that actually sends it. In theory it would help with things like trying to interrupt something during a telnet session (telnet is one application that does exist in this library), but the telnet clients seem to not send it when I would expect, so the need for it did not look that great and probably implementing it would just unnecessarily complicate things without any real benefit.

Also, currently IP packet fragments are not supported by the library so TCP tries to keep everything packet sized, i.e. data must fit into chunks that can travel inside one Ethernet packet. Also, in order to keep things simple incoming data can only be appended to the internal buffers in order (i.e. no holes are allowed). Window size is set accordingly. It is not good for performance, but this TCP implementation was only intended to provide a connectivity option. It is fine for light use such as browsing a couple of pages on a web interface or accessing the command line over telnet but if you need to download or upload a lot of data fast you should get a more full-featured network stack.

I had a web server and a telnet server running on top of this TCP for years now, and they work reasonably well.

I can transport the Packetized Communication Protocol over this TCP but bulk data transfer is obviously slower than what the underlying hardware would be capable of. _Just remember that TCP makes guarantees that data is actually delivered, not how fast it gets there._

There are some deviations from standard behavior, mainly related to how sockets wither and die under various conditions, e.g. when a client connects and disconnects quickly without sending any useful data. This is to make it workable on systems with limited resources where keeping non-functioning sockets around for a long time can prevent the system from using the resources they hold for something actually useful. On a big system that may not be a problem, but on something small with only a few socket handles not recycling them in a timely fashion can cause the system to becomes non-responsive.

Even as it is, I was sometimes probably more conservative than I could have been, but I have tried to find a balance.
