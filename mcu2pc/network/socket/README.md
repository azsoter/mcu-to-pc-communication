# Socket API

A socket interface for the network code. For TCP sockets are necessary since that is the only interface application code can meaningfully interact with TCP.

UDP can be used without the socket interface since this implementation allows access to 'raw' UDP packets, but a more traditional socket interface is provided here.
