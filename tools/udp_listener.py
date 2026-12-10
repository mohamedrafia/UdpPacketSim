#!/usr/bin/env python3
"""Minimal UDP listener to inspect UdpPacketSim payloads (Wireshark alternative)."""
from __future__ import print_function
import argparse
import socket
import struct
import sys


def hexdump(data, width=16):
    lines = []
    for i in range(0, len(data), width):
        chunk = data[i : i + width]
        hexpart = " ".join("%02X" % (b if isinstance(b, int) else ord(b)) for b in chunk)
        lines.append("%04X : %s" % (i, hexpart))
    return "\n".join(lines)


def parse_header(data, big_endian=True):
    if len(data) < 12:
        return None
    endian = ">" if big_endian else "<"
    data_len, dest, serial, src = struct.unpack(endian + "HBxIB", data[:8])
    # bytes 8..11 reserve
    return {
        "data_len": data_len,
        "dest_id": dest,
        "serial": serial,
        "src_id": src,
        "reserve": data[8:12],
        "crc": data[-2:],
        "app": data[12:-2] if len(data) > 14 else b"",
    }


def main():
    ap = argparse.ArgumentParser(description="UDP payload sniffer for UdpPacketSim")
    ap.add_argument("--host", default="0.0.0.0")
    ap.add_argument("--port", type=int, default=61440)
    ap.add_argument("--count", type=int, default=0, help="0 = forever")
    ap.add_argument("--little", action="store_true")
    args = ap.parse_args()

    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.bind((args.host, args.port))
    print("Listening on %s:%d ..." % (args.host, args.port))
    n = 0
    while True:
        data, addr = sock.recvfrom(65535)
        n += 1
        print("\n#%d from %s len=%d" % (n, addr, len(data)))
        print(hexdump(data))
        h = parse_header(data, big_endian=not args.little)
        if h:
            print(
                "APL: DataLength=%d DestID=0x%02X Serial=%u SrcID=0x%02X CRC=%s"
                % (
                    h["data_len"],
                    h["dest_id"],
                    h["serial"],
                    h["src_id"],
                    " ".join("%02X" % (b if isinstance(b, int) else ord(b)) for b in h["crc"]),
                )
            )
        if args.count and n >= args.count:
            break
    return 0


if __name__ == "__main__":
    sys.exit(main())
