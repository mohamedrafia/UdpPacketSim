SCIXL K5D Cyan fix
==================

Replace these two files in the SCIXL K5D project:

  SCIXL_K5D_v_1_6_2_0/Communication/UDPCommThread.cpp
  SCIXL_K5D_v_1_6_2_0/Communication/UDPCommThread.h

with the files in this folder's Communication directory, then rebuild SCIXL K5D.

What the fix does
-----------------
A received UDP datagram longer than 2 bytes no longer marks the EI link up by itself.

The packet is accepted only when:
  - it is at least 14 bytes (12-byte header + 2-byte CRC)
  - the DataLength field matches the received size
  - ValidateCRC() passes

Bad CRC, truncated, wrong data length, garbage, and other invalid datagrams
are discarded. While only those packets arrive, SCIXL counts the receive cycle
as a communication failure. After more than 5 failed cycles, the display returns
to the Cyan no-communication state.

A valid packet still marks communication OK.

Comments in the changed code use:
  28-12-2026
  Fix to Keep the SCIXL Application in Cyan when Invalid data, Bad CRC, Wrong data and Garbage values are sent by any simulator through wire in UDP.
