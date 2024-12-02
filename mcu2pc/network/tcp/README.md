# TCP/IP

The TCP implementation in this library is intended to be a functional and able to support a HTTP server / web interface as well as other TCP applications as needed.
It was not designed for performance and non-essential features have been ignored unless they had some benefit (such as timestamps and keep alive).

At first it was more of an exercise to try if I can even do it (during COVID lockdown I had a lot of time to burn), but it came out OK. In fact the TCP state machine bring up was relatively quick and uneventful, but I have done it before. I ended up spending way more time on things like getting all the IPv6 stuff to work, but that was much later.

I had a web server and a telnet server runnign on top of this TCP for years now, and they work reasonably well.

There are some deviations from standard behavior, mainly related to how sockets wither and die under various conditions, in order to make it workable on systems with limited resources where keeping non-functioning sockets around for a long time can prevent the system from using the resources they hold for something actually useful. On a big system that may not be a problem, but on something small with only a few socket handles not recycling them in a timely fashion can cause the system to becomes non-responsive. Even as it is, I was sometimes probably more conservative than I could have been, but I have tried to find a balance.
