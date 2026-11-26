# Transporting Data Using Datagrams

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

## Preamble

The purpose of this document is to describe how to use small finite size datagrams to send and receive data between two machines. Software may want to send and receive some amount of data, that can be larger than datagram packet size, so it would be desirable to transmit larger buffers and reassemble them on the remote end.

The original question was if an Ethernet interface can be used that limits the amount of transmitted data to 1500 bytes. Since raw ethernet is not very friendly to use on Windows another question is if adding an IP and a UDP header may in fact make it work easier in a network where communication with Windows machines is needed. Having IP also adds the ability to communicate long distance, so long as IP packets can be routed between the two machines. Only data chunks that fit into one ethernet frame are considered, not IP fragmentation. This is to limit the amount of software code or hardware logic needed to implement the communication protocol.

Unfortunately, UDP datagrams can be legally lost, and if they are sent over a busy network, especially long distance some of them WILL be lost.

An acknowledgement mechanism can help, but care must be taken to handle special cases, such as when an acknowledgement has been lost and data is resent. If the data causes some action to be performed on the remote end, it may be undesirable to perform the action again if the datagram is retransmitted.

This document describes a minimalistic approach to make it work, considering the needs of small embedded systems. In particular, the idea is that most of the functionality can be implemented in hardware logic (such as an FPGA) thus not limiting the speed by the performance of an embedded processor.

## Terminology

Application Software - Software outside what is needed to implement this protocol.

Datagram - A packet of data that can be transmitted 'atomically' as far as the rest is concerned.

Peer - One of the devices talking using this protocol, emphasizing that it is not necessarily a client sever relationship, roles are symmetrical.

Request - A datagram sent by one peer to the other that is used to carry data or initiate some transaction.

ACK datagram - Acknowledgement that a request has been received and being processed. It only confirms the datagram has been received and its payload can be delivered to the Application software, it does not confirm if the application software has any use for it, that is up to higher level protocols to deal with.

NACK datagram - Indicates "not acknowledgement" (refusal). It indicates that a datagram has been received but there is some problem with it, e.g. there is no buffer to deliver it to, or the buffer space is not sufficient to hold it - things of that nature.

User data packet - A series of bytes that may or may not fit into one datagram. The assumption is that user data that needs to be transmitted at a time is packetized and packets are finite in length.

Transaction - Sending a user data packet to the peer and making sure that the peer has received it (data chunks need to be acknowledged).

Tag - An identifier indicating the purpose of a user data packet, in principle it is for the application software, the handler of this protocol only needs to be aware of it so that the data can be delivered to the right buffer.

## Datagrams

For the purpose of this document data that can be transmitted in one operation is considered to be a datagram. There is some willful ignorance about how it is physically transmitted, thus UDP packets will do, but so would e.g. bare ethernet frames. There is no integrity check at this time, because the intent is to use IP+UDP for transmission (which have checksums) so the lower level protocol already provides some integrity. Also the user data transmitted may have the ability to use its own integrity check, thus adding another checksum was skipped since it can slow down particularly software implementations. The assumption is that if the data is damaged in transit either a lower level protocol will reject it or the higher level one will reject the used data packet.

A datagram consists of a datagram header and a payload. The payload is just some bytes representing a section of the user data packet.

### Datagram Header

| Position | Field Name | Length | Description |
| --- | --- | --- | --- |
| 0   | Type | 1 byte | Identifies what kind of packet this is. |
| 1   | Retransmit count | 1 byte | For debugging only. |
| 2   | Tag | 2 bytes<br><br>Big endian | Tag identifying the nature of the user data. It is opaque to this protocol, only used when selecting the appropriate buffer. |
| 4   | Offset | 4 bytes<br><br>Big endian | Usually the offset of a data segment within a user data packet. Some packet types use it for other purposes. |
| 8   | Transaction ID | 4 bytes<br><br>Big endian | Identifies the transaction. |
| 12  | Length | 2 bytes Big endian | The length of the datagram_. While previously an explicit length field was assumed to be unnecessary, it seems that some potential mechanisms for transport cannot provide reliable means to establish datagram length. E.g. A datagram consisting only of a header would be smaller than the smallest Ethernet frame thus it would have padding bytes appended to it. It is better to have an explicit length._ |
| 14  | Reserved | 1 byte | Reserved, set to 'H'. |
| 15  | Header size | 1 byte | The size of this header (20). |
| 16  | Timestamp | 4 bytes | 4 bytes of time stamp, should be 1ms resolution, but the implementation may use a different unit. |

### Datagram Type

| Numeric Value | Name | Send by | Meaning |
| --- | --- | --- | --- |
| 0x00 | Data Segment | Sender | Data segment in a multi-datagram transaction. The Offset field indicates where the data goes inside the buffer. |
| 0x01 | Segmented Start | Sender | Start a multi-datagram transaction. The Offset field is the size of the buffer needed. **May contain data payload.** |
| 0x02 | Segmented End | Sender | The end of a segmented transaction. **May contain data payload.** |
| 0x03 | Full packet | Sender | Single datagram transaction, Offset should be set to 0. The payload is the entire data sent. |
| 0x04 | Data segment ACK | Recipient | Data segment has arrived and it is being copied to the user buffer. |
| 0x05 | Segmented Start ACK | Recipient | Multi-datagram transaction has bene initiated, buffer is ready to receive data. |
| 0x06 | Segmented End ACK | Recipient | Recipient acknowledges that the multi-datagram transaction has been finished, data is being passed to the application software. |
| 0x07 | Full packet ACK | Recipient | Single datagram representing a transaction has been received and processed. |
| 0x08 | Data Segment NACK | Recipient | Data segment has arrived but cannot be processed (we are not in the middle of a multi-datagram transaction, offset is outside the buffer, etc.). |
| 0x09 | Segmented Start NACK | Recipient | Multi-datagram transaction cannot be initiated (no buffer space, application software does not want it, etc.) |
| 0x0A | Segmented End NACK | Recipient | It could indicate that a multi-datagram transaction should not end (e.g. there are gaps in the buffer). However this check is not implemented currently, so this datagram type is not actually used. |
| 0x0B | Full packet NACK | Recipient | Single datagram representing a transaction has been received but cannot be processed (not sure if it will come up, e.g. if software does not want it). |
| 0x0C | System Request | Either peer | System Request datagrams are not for application software use, but to be used by this protocol internally. The actual function is encoded in the Tag field. Request that the peer resets it transmitter and receiver, notification that our transmitter and receiver has been reset. Echo request and Echo reply to check if the peer is still alive. |

### Transaction ID

The Transaction ID is a mechanism to avoid using stale datagrams that arrive late / out of order.

When one peer wishes to initiate a new transaction, it generates a new transaction ID by incrementing the previous one. When a peer receives a datagram that would start a new transaction it checks the transaction ID against the highest one seen during the communication. If the transaction ID in the datagram is smaller than the datagram is assumed to be stale and thrown away.

### Header size

The size of the datagram header. It is included for forward compatibility in case the size of the header changes in later versions and some software may need to interact with devices running different versions.

### Timestamp

This version includes a mandatory time stamp. Normal packets are supposed to set it to a clock source which is supposed to have 1ms resolution (although an implementation may choose a different resolution). Acknowledgment packet and other response packet (Echo reply, connect accept, etc.) should just echo the time stamp of the packet they are responding to. The peer will use this information to estimate round trip timing and use it for making decisions about when / how often retransmit packet. If a packet is retransmitted its time stamp should be updated before resending.

### Acknowledgement Packets

Normally upon receiving a request an acknowledgement is sent back to indicate that it has been received. The ACK datagram should use the same Tag and Transaction ID as the request being acknowledged. For packets where the Offset field is meaningful it also should be set to be the same as the request.

Acknowledgment packets (ACK, NACK) should echo the time stamp of the packet they are responding to.

### Segmenting Data

Not all user data packets will fit into one datagram. If it does it can be sent in one datagram and the transaction ends when the acknowledgement from the peers is received.

If the user data packet is large it has to be sent as multiple datagrams. The transaction starts by sending a 'Start Segmented Transaction' datagram which contains the length of the user data packet in its Offset field. The transaction ID used by this datagram shall be used up till the entire user data packet is delivered as it is considered to be a single transaction. The Tag and length contained in the 'Start Segmented Transaction' request should allow the selection of an appropriate buffer where the user packet pieces will go. Once the peer is satisfied that the buffer is available it can send the ACK datagram.

The actual data is sent in 'Segment' requests. The Offset field indicates where inside the buffer the payload of each datagram will go. Each datagram is acknowledged separately. The transmitting peer should not send the next segment until the ACK for the previous one has been received. Technically segments do not need to be sent in order, but there does not seem to be a good reason not to send them that way.

When the entire user data packet has been received by the peer the transmitting side sends an 'End of Segmented Transaction' request with the same Transaction ID as was used during the entire segmented transaction. The transaction officially ends when the ACK from the peer is received.

## Retransmissions

Networks may and sometimes do loose packets. It means that **both request and acknowledgement packets may get lost.** To deal with that, the following actions are to be taken:

### Transmitting side

Make sure that each transaction has a unique transaction ID that is larger than the previous ones.

Transmit the datagram and wait for the receiving side to send an acknowledgement. If the acknowledgement does not arrive within a reasonable time limit send the datagram again and wait for the acknowledgement again. Do this until either an ACK or NACK packet arrives, or some reasonable number of attempts is exceeded. In the latter case bail out.

#### Processing ACK/NAC datagrams

Full packet ACK/NACK is assumed to be valid if the transaction ID matches the last sent (should be the same as the request).

Segmented transaction start ACK/NACK is valid if their transaction ID matches the transaction ID for segmented transmission (recorded when the segmented transaction request packet is sent). The ACK puts the transmitter into segmented transaction mode (does not really mean much). The NACK cancels segmented transmission mode.

Segment datagram ACK/NACK is valid if the transaction ID matches the current segmented transmission. A NACK aborts the entire segmented transmission.

Segmented transaction end ACK/NACK ACK/NACK is valid if the transaction ID matches the current segmented transmission. Both take the transmitter out of segmented transmission mode.

### Receiving side

#### Full packet datagrams

If not in the middle of a transaction and a Full packet datagram arrives check if the transaction ID is higher than the highest seen.

If it is higher, this is a new transaction, process the packet, send an ACK and record the transaction ID.

If the transaction ID is the same as the last one: If the transaction ID is the same as the last one that we ACK-ed, send an ACK otherwise send a NACK (assume the packet has been seen and rejected).

#### Start segmented transaction datagrams

Similar to the full packet datagrams, if the transaction ID is new (higher than before, process everything normally). This packet causes the receiver to go into a segmented transaction mode, segments may be processed.

If it is the same as the last one, the ACK/NACK may have been lost.

Check the current transaction ID of the ongoing segmented receive as well as other parameters (are we even in the middle of a segmented receive). If they check out assume this is a duplicated request and send an ACK. If they do not check out send a NACK.

**Note:** _In theory a Full packet (short) transaction could take place in the middle of a long segmented transaction, which could be useful to e.g. do something urgent in the middle of a longish data transfer. Not sure if allowing it would make a potential hardware implementation more complicated though, TBD._

#### Data segment datagrams

Only process packets if the transaction ID in the datagram is the same as the transaction ID recorded during the processing of the last 'Start segmented transaction' datagram. Simply ignore other datagrams.

It is safe to process duplicate packets (they do cost time, but cannot do other harm) so just mindlessly process anything with the correct transaction ID. During processing we check if we are even in the middle of a segmented transaction, so stray data segment datagrams will be rejected.

#### End segmented transaction datagrams

If it has the correct (recorded by the start segmented transaction datagram) transaction ID we just send an ACK (_currently there is no condition that leads to a NACK, if that is implemented in the future, we have to handle it_).

Receiver comes out of the segmented transaction mode.

### Bulk Transfer of Data Segments

One way of transferring data segments is to send each segment the usual way with each data packet waiting for an ACK before sending another one. This should work under any circumstances where datagram packets are delivered at all. It does, however, require a wait for an acknowledgement before sending the next packet. Especially on low performance systems it can result in poor performance because the already slow CPU spends time waiting for acknowledgements to come in in between preparing and transmitting new packets.

An alternative way has been implemented which seems to have better performance so long as the receiving side is able to actually receive and process packets at around the same rate or faster as the transmitting side can send them. It can be summarized as follows:

- Create a bitmap where each segment is represented by a flag and set each flag to false.
- Send out all the segments whose flag is false, back-to-back.

_Note: A short wait (inter datagram gap) can help by reducing traffic and the work needed to deal with duplicate packets. Another technique that seems to be just as efficient is if the sender knows how many datagrams the receiving side can buffer (call it the windows size), sent them and make sure that the number of not yet acknowledged datagrams does not exceed the size of this window._

- When an ACK is received (in the background) flip the corresponding flag to true.
- After all segments have been sent start the whole process again from step 2 and repeat multiple times before giving up or before all flags are true.
- Finally, if ran out of retries, recheck if all segments have been acknowledged (pass / fail).

The idea is to keep the CPU busy pumping out datagrams whenever possible until all segments have been acknowledged. This may create extra traffic if the receiving side is slow to respond, but it does seem to work faster than the alternative, at least on local connections.

## System Requests

System requests do something other than data transfer. They perform some operation on the state of the protocol handler itself. Here is a list of system requests defined by the protocol.

| Numeric tag value | Name | Function |
| --- | --- | --- |
| 0x0000 | Echo Request | The peer is requesting the send the payload back in an Echo reply packet. It can be used to check if the peer is still up and running, or e.g. to check how long it takes to get a reply back. |
| 0x8000 | Echo Reply | The reply to an echo request. The payload from the request is sent back. |
| 0x0001 | Reset Request | Reset communication state, particularly transaction IDs are reset. |
| 0x0002 | Reset Notification | Tell the peer that the communication state has been reset, usually a reply to a Reset request, but can be unsolicited. |
| 0x0003 | Disconnect Request | Request to break up a connection (i.e. the peers will no longer be connected). |
| 0x8003 | Disconnect Accept | Accept the request to disconnect (peers will no longer be connected). |
| 0xC003 | Disconnect Reject | Reject a request to disconnect, usually sent if the peer is not connected in the first place. Other uses TBD. |
| 0x0004 | Connect Request | Request to establish a connected state with a peer. |
| 0x8004 | Connect Accept | Accept a connect request (establish that the peer is connected to us). May also be sent if we are already connected but the same peer is sending a another connect request. |
| 0xC004 | Connect Reject | Reject a connection (a good reason would be if we are already connected to another peer). |
| 0x0FFF | Discovery Request | This is usually broadcast on the local network by the console looking for devices. Should be answered by a discovery reply sent to the address where the Discovery request was coming from. |
| 0x8FFF | Discovery Reply | Sent as a response to a discovery request. While the request is normally broadcast the reply should not be.<br><br>The **offset** field contains the role:<br><br>0x**01**xxxxxx : Device<br><br>0x**02**xxxxxx: Console |

## Establishing a Connection

Normally one node, which is typically the console app, sends out a Discovery Request. Devices that receive it answer with a discovery reply. The user then chooses a device to control.

The console side sends a Connect Request and the device needs to answer with a Connect Accept. Both sides record where the peer is (such as IP address, MAC address, UDP port number, etc.) so that each side can initiate sending a datagram to the peer (as opposed to just sending a reply to wherever a request came from). When connecting the datagram handler machinery is supposed to be reset.

If the Connect Request or Connect Accept has a payload it consists of options which have the following format:

| Len | 1 byte | The length of this option is<br><br>2 \* (len + 1) |
| --- | --- | --- |
| Type | 1 byte | Identifies which option it is. |
| Option_value | An array of big-endian 16-bit numbers.<br><br>Zero or more items. | The option's value. |

The following options have been defined:

| MinSegmentSize | 0x01 | 2 bytes | The smallest segment the sender can send.<br><br>Can be checked against MTU-s etc. and the connection can be terminated if it is not going to work. |
| --- | --- | --- | --- |
| MaxPayloadSize | 0x02 | 2 bytes | The size of the largest payload the sender can receive.<br><br>This may depend on MTU-s etc.<br><br>This determines how big segments can be sent in one packet.<br><br>There is no obligation not to use smaller segments. It simply means that larger ones will not work. |
| MaxDataSize | 0x03 | 4 bytes | The largest data blob the sender is able to receive.<br><br>It usually depends on available memory / buffer size. |
| WindowSize | 0x04 | 4 bytes | The number of datagrams the receiver can buffer before it starts losing packets. E.g.: The number of Ethernet receive buffers. |

The connection can be disconnected by using the Disconnect Request and Disconnect Accept datagrams.

Devices sometimes reboot and programs get restarted and the peer may not necessarily know that it has happened. To deal with that currently two measures are implemented. A device that is already connected will accept a connection request if it is coming from the same peer (console) as the already established connection. This allows a console application that was shut down prematurely without properly disconnecting to reconnect to the same peer if the user selects the same peer.

If the device receives traffic that is only supposed to happen after a connection is established, it assumes that its peer (the console app) stayed connected while the device itself has rebooted and did not notice what was going on. The connection needs to be reestablished. In order to achieve that the device will send a Disconnect Request to break up the now stale connection. That should cause the peer (console app) to hang up and force the user to reconnect establishing a clean new connection.

## Encapsulating Packetized Data

Another document entitled "Packetized Communication Protocol" describes a protocol how to send data in packets destined to fulfill various purposes over a channel that can deliver a series of bytes.

This protocol can deliver series of bytes to another machine; thus, the other protocol can be wrapped into datagrams described in this document and delivered that way to the other machine.

There are two main cases to consider:

A packet of data including header and CRC may fit into a single datagram. In that case a Full Packet datagram should be used to wrap the data packet and the entire packet delivered at once to the peer.

If the data packet (including header and the optional CRC) is larger than what would fit into a datagram a segmented transaction can be used to deliver it.

Depending on the application's actual needs and other system design considerations there are two main ways to do it. One is that the application code prepares a buffer which contains everything including the packet header, packet payload and checksum and simply sends it is a large buffer to the peer. This does not require the datagram protocol to be aware that it is encapsulating anything. It still has the tags to inform the recipient what the incoming data is for.

On the other hand, having more information early may be beneficial for certain applications, also by making the transporting mechanism aware of what is actually happening it may be possible to offload some work to hardware on the fly. E.g. If part of the datagram protocol is done automatically by hardware logic it could perform CRC calculations on the fly instead of slower software having to deal with it as a separate step, also there is no need to prepare a buffer containing everything (e.g. the header may not be part of the original buffer).

An alternative is to encapsulate a data packet in a specific way that exposes what is being encapsulated.

The following has been implemented:

Send the packet header as the payload of the Segmented Start datagram. Then send all the segments (adjusting the offset from the buffer with the size of the header, thus the first segment has an offset of _sizeof(packet_header))._ Once all data segments have been delivered, send the Segmented End datagram with the CRC in its payload (if a CRC is required).

This allows more freedom for the receiver in how to deal with the incoming packet (since it can see the header early and can be more aware which portion is travelling in which datagram) as well as leave it open when and how to calculate a checksum.

## Missing: Interface Definition

We will need one, especially if things are to be implemented in hardware.