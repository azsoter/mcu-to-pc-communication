# MCU to PC communication Library

 Communication Library between MCU and a PC (or multiple MCUs).

Screen shots are taken with a device running the Nucleo example from the [examples repo](https://github.com/azsoter/mcu-to-pc-examples).\
I have separated the examples from the library proper since it contains vendor specific code that may be irrelevant if one is using some other hardware.\
There is also a separate [Console App](https://github.com/azsoter/mcu-to-pc-console) written in C# to be run on a PC for talking to the device using some of the protocols included in this library.

 In all embedded projects I have ever worked on there came a time when there was some need to communicate with the device. It could be as simple as typing on a serial port, but some communication was always needed.

 I much prefer having some sort of command line to simply pressing keys to make a selection from a menu. Among other things a proper command line is a lot easier to automate if one ever has to communicate with the device from some piece of software running on another computer or device as opposed to a human staring at the screen and pressing keys.

 But that is the easy part, sometimes more complex communication is needed or binary data needs to be sent sometimes in both directions. One may need to send multiple different types of data through the same physical channel. I had to do that before in real life projects. I have implemented several schemes before to communicate with a PC or to allow microcontrollers to talk to each other.

 The packetized protocol included in this library is supposed to be a sort of Swiss Army Knife of communication which is while simple to implement yet it can serve all sorts of different needs. It is somewhat more complex than what I have done before, but only slightly, in return it is more organized. At the time when I started working on it I wanted to use it in some real-life project, but it has never happened, so I am just making it open source, perhaps someone can find some use for it. It was never given a fancy name, inside these documents I will just refer to it as the Packetized Communication Protocol or just Packetized Protocol for short.

 The rest of the library, including the network stack in it, came from trying to define various channels that can be used to transport the packets of this protocol.
 
 Of course having TCP/IP opens up other options, such as the possibility of having a web interface, or simply using a telnet client to gain access to a command line in the device. Certainly having a network interface makes it easier to fit the device into some sort of infrastructure.

 E.g. Ping by name (mDNS):

    C:\\>ping nucleo.local

    Pinging Nucleo.local [fe80::280:e1ff:fe00:0%20] with 32 bytes of data:
    Reply from fe80::280:e1ff:fe00:0%20: time<1ms
    Reply from fe80::280:e1ff:fe00:0%20: time<1ms
    Reply from fe80::280:e1ff:fe00:0%20: time<1ms
    Reply from fe80::280:e1ff:fe00:0%20: time<1ms

    Ping statistics for fe80::280:e1ff:fe00:0%20:
        Packets: Sent = 4, Received = 4, Lost = 0 (0% loss),
    Approximate round trip times in milli-seconds:
        Minimum = 0ms, Maximum = 0ms, Average = 0ms


 A fully functional Forth implementation in C is also included which can function as a command line interpreter and allows scripting (scripts running right on the target) in various situation. In some configurations the Forth command line is also accessible using a telnet client:

 ![Putty Telnet Session Running Forth](./Putty-Telnet.png)
 
An HTTP server is also included to facilitate controlling the device through the web.

![Web Interface](./Web-Interface.png)

But the network stack wasn't intended to be a full implementation with all the possible features, it was originally intended to just have enough to support sending UDP packets at least over the local network, but it has grown into an exercise with how little one can get away with and still have practical and useful functionality. It may be useful in some embedded systems but for any serious networking a more complete implementation of TCP/IP is perhaps a more appropriate choice.

*And before anyone else comments on it: No people who are entirely sane do not write a TCP/IP implementation when they are bored.*

*My only excuse is that I was locked up inside my apartment during the COVID19 lock down. Who can claim that everything they did during that time was entirely rational?*


