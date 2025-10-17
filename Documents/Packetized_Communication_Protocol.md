# Packetized Communication Protocol

    Copyright (c) Andras Zsoter 2020-2025.
    Permission is hereby granted, free of charge, to any person obtaining a copy
    of this software and associated documentation files (the "Software"), to deal
    in the Software without restriction, including without limitation the rights
    to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
    copies of the Software, and to permit persons to whom the Software is
    furnished to do so, subject to the following conditions:

    The above copyright notice and this permission notice shall be included in
    all copies or substantial portions of the Software.

    THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
    IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
    FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
    AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
    LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
    OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
    THE SOFTWARE.

## Goals

To create a packetized protocol suitable for processor to processor communication in an embedded system.

- It is desirable that the same protocol should be usable for high and low speed communication (e.g. over a two wire UART and over a reliable bulk FIFO with handshake).
- A more than a few messages need to be supported, possibly more than 256, and some of them may not be known at the time the protocol is implemented (used defined messages).
- It may be desirable to know if a message was received and understood by the destination device, so some acknowledgment mechanism needs to be supported.
- The implementation should allow more than one communication channel (one microcontroller may communicate with several other microcontrollers or computers).
- There should be some integrity check.
- There should be some recovery mechanism if e.g. bytes are lost the entire channel should not just become unusable.

## Details

### Packet Format

Data is transmitted as packets, each packet has a header, and it may have a payload.

Data packets start with a start byte, currently it is counted as the first byte of the header. After the packet if the 'Use CRC' flag is set in the header a 32bit CRC is transmitted (little endian), finally an end byte is transmitted to serve as a landmark. These bytes serve as landmarks if a recovery is necessary, they also give some confidence that the right number of bytes have arrived. In order not to require a lot of processing power the start and end bytes are not escaped inside the packet, so their only serve as rough points of reference when e.g. trying to do an error recovery.

The data header has the following fields:

| Byte 0 | 1 byte | Start byte | '{' |
| --- | --- | --- | --- |
| Byte 1 | Bitfields in 1 byte | Info | Bit 7 : Reply (ACK) flag.<br><br>Bit 5-6 : NACK flags.<br><br>Bit 6 : Wants ACK flag (valid on request only).<br><br>Bit 4 : Use CRC Flag.<br><br>Bits 0-3 : Routing (subsystem). |
| Byte 2 | 1 byte | Type | Packet type (codes are per subsystem) |
| Byte 3 | 1 byte | Header Checksum | Adding together all header bytes should yield 0. |
| Bytes 4-7 | 32bit little endian | Payload Length | The length of the payload. |

The payload is just a series of bytes, after the payload an end byte is sent which is not included in the payload length.

### Routing

The following subsystems are defined:

| Numeric value | Subsystem | Function |
| --- | --- | --- |
| 0x00 | System | System messages such as echo request (to 'ping' the other side), printed text, user break and hang up. |
| 0x01 | Command | Commands that need to be executed. Currently the only type implemented is type = 0x00 CLI command text. Binary commands may be added on systems that don't have a text command interpreter. |
| 0x02 | Streaming | Streaming data that is sent as an update so long as it is turned on, such as telemetry or live video. |
|     |     |     |

### Packet Types

The total number of messages (not counting ACK packets) possible in the system is 16\*256 = 4096. (The number of subsystems multiplied by the 256 packet types.) These are broken up this way instead of having a monolithic e.g. 2 byte name space so that various subsystems (e.g. different microcontrollers in the system) may be implemented independently and each can have its own set of custom messages which sounds more manageable, especially if different teams work on each one.

Message packets are a communication mechanism, on small systems a separate message for each operation that the system can perform may be appropriate. On larger systems with hundreds of commands it may very well be easier to have some sort of command interface and transmit commands through this mechanism instead of trying to implement lots of message types. Discussing command interfaces is outside the scope of this document.

In the base implementation the only subsystem is SYSTEM (code: 0) which leaves 15 more to be used by the application designer.

### Reply / Acknowledgment Packets

The receiving end may send back an acknowledgement (reply) packet to indicate various conditions.

- The request has been received, processed (possibly including the result of the operation in the reply packet's payload (ACK/REPLY).
- To indicate that it has received a packet but did not recognize it, this may indicate a packet type that is not implemented on the receiving end (NACK UNKNOWN).
- To indicate that it has received a packet, tried to process it but failed (run out of buffer space, some operation has failed while trying to act on the packet, etc.). (NACK ERROR)
- To indicate that something that looked like a packet was received but it appears to be damaged, e.g. it was not followed by an end byte or if the CRC check is enabled for the packed the CRC does not match. (NACK DAMAGED) This indicates that resending the packet may work, however there is no plan to add a retransmit mechanism.

#### Meaningful flag combinations

| Numeric value | Meaning |
| --- | --- |
| 0x00 | Request packet |
| 0x10 | Request packet with CRC. |
| 0x40 | Request packet that explicitly needs an acknowledgement. |
| 0x50 | Request packet that explicitly needs an acknowledgement with CRC. |
| 0x80 | ACK Packet. |
| 0x90 | ACK Packet with CRC. |
| 0xC0 | NAK - Unrecognized packet. |
| 0xA0 | NAK - Error. |
| 0xE0 | NAK - Damaged. |

## Currently Implemented Packet Types

Not much yet, but here it comes…..

### System Subsystem

| Sub system | Type | REQ / ACK | Name | Description | Payload |
| --- | --- | --- | --- | --- | --- |
| 0x00 | 0x00 | REQ | Echo Request | Request the other side to send back the payload in an ACK packet. | Some user defined series of bytes. |
| 0x00 | 0x00 | ACK | Echo Reply | Encapsulates the bytes sent by an echo request. | Bytes from the corresponding Echo Request's payload. |
| 0x00 | 0x01 | REQ | Hang Up | Request to hang up the connection (_currently we don't really do anything, but here we could e.g. close the serial port_). | None. |
| 0x00 | 0x02 | REQ | Break | User Break (e.g. to stop a command interpreter). _Currently it does nothing as we don't have a command interpreter yet._ | None. |
| 0x00 | 0x03 | REQ | Debug Print | This is used to encapsulate printed text intended for debugging purposes.<br><br>We can print using this to the console. | A series of ASCII characters. |
| 0x00 | 0x04 | REQ | STDOUT Print | Normal printed text in case the device wants to use this protocol to print. | A series of ASCII characters. |
| 0x00 | 0x05 | REQ | STDERR Print | Printed text that would go to STDERR in case the device wants to use this protocol for printing. | A series of ASCII characters. |
| 0x00 | 0x06 | REQ | Get Property | Get a system property (e.g. system time). | The first two bytes in the payload identify the property.<br><br>Currently the only one defined is 0X4d54 for system time.<br><br>Everything is little endian. |
| 0x00 | 0x06 | ACK | Get Property | The response to the Get Property request. | The first two bytes in the payload identify the property.<br><br>E.g. For getting the time the first two bytes will be 0x54, 0x4d followed by the time since the Un\*x time epoch, in milliseconds (64bits, signed) in little endian order. |
| 0x00 | 0x07 | REQ | Set Property | Set a system property (e.g. system time). | Same format as the Get Property ACK. |
| 0x00 | 0x08 | REQ | Reboot | A request that the recipient should reboot.<br><br>ACK can be sent before the reboot. Connection typically needs to be re-established after the device has booted up again. | None. |
| 0x00 | 0x09 | REQ | Solicit | A request that the sender wants the recipient to send it a specific type of message. | Two bytes, the first is the subsystem and the second is the packet type requested. |
| 0x00 | 0xFF | REQ | Protocol Test | Used for testing the protocol during development. | A series of bytes. |

### Command Subsystem

| Sub system | Type | REQ / ACK | Name | Description | Payload |
| --- | --- | --- | --- | --- | --- |
| 0x01 | 0x00 | REQ | CLI Command request | Command text to be executed by the command line interpreter. | A series of ASCII characters. |
| 0x01 | 0x00 | ACK | CLI Command Response | The response from the command interpreter including the text printed. | A series of ASCII characters. |
| 0x01 | 0x00 | NACK | CLI Command Error | The response if the command resulted in an error. May include human readable text. | A series of ASCII characters. |
| 0x01 | 0x01 | REQ | CLI Console. | Command text to be executed by the command line interpreter.<br><br>Result is not sent back in the ACK, any output is sent in one of the SYSTEM PRINT packets. | A series of ASCII characters. |
| 0x01 | 0x02 | REQ | CLI SCRIPT TEXT | Command text that can be executed by the command interpreter, but it is sent for buffering.<br><br>The interpreter supposed to have a command to execute a previously uploaded script. | A series of ASCII characters. |

### Streaming Subsystem

| Sub system | Type | REQ / ACK | Name | Description | Payload |
| --- | --- | --- | --- | --- | --- |
| 0x02 | 0x00 | REQ | Start | Start sending data packets. | 1 byte identifying what kind of data (type) is requested. |
| 0x02 | 0x01 | REQ | Start | Stop sending data packets. | 1 byte identifying what kind of data (type) should be stopped. |

## Implementation Notes

The implementation should take it into account that different physical channels may be used to transmit the packets described in this document. The exact nature of how the transmitter and receiver works may vary depending on the physical implementation. E.g. It may make sense to poll for data from a serial line in a receiver task and process the header and payload in line in the context of the task.

Some higher throughput channels, especially if speed is an issue may require to e.g. do the first processing on a header from an interrupt and only deal with payload in the context of some task.

The shared part of the processing code should respect that.

Also not all channels in the same system are necessarily created equal, thus the implementation should support instantiating the protocol multiple times with possibly different physical channels.

Most of the time it is undesirable to use intermediate buffers inside the protocol, after a header is processed data should be received to the buffer/variable/memory area where the application is going to access it. Thus while a small scratch buffer should be provided to process housekeeping packets (such as echo requests) most buffers may belong to other software components that are only used by the communication protocol to transfer data to / from. After the transaction has finished they may become unavailable (e.g. once some data is transmitted the buffer it was sitting in may no longer be available for the communication protocol, e.g. to do a retransmission, even if it turns out to be desirable).

Currently there is no retransmission planned, but it is possible to signal that a request packet was most likely damaged during transmission. The application may take appropriate action (e.g. generate a replacement packet). There is no acknowledgement of acknowledgements, thus if an ACK packet is lost the only possible corrective action is to time out (only wait for it for a limited time) and then send another request to the same effect. If that is not an appropriate solution instead of an ACK packet the results of an operation, collected data, etc. may be sent using some specifically created packet type that serves as response data for a certain type of request.