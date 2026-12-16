/**
 * @file Crc16.h
 * @brief UDP communication CRC (project table method from UDPCommThread::GetCRC).
 *
 * C++98. Packet build always computes with the existing GetCRC tables.
 * UI may then leave that CRC (Existing) or force a non-matching value.
 */
#ifndef UDPPACKETSIM_CRC16_H
#define UDPPACKETSIM_CRC16_H

#include <cstddef>

/**
 * CRC algorithm used when building the field (always existing UDP GetCRC).
 * UI "Existing" / "Not matching" is ECrcSelect in PacketConfig.h.
 */
enum ECrcMode
{
    CrcMode_UDP     = 0, /**< CRCTblUDP1/CRCTblUDP2 GetCRC */
    CrcMode_CCITT   = 0, /**< alias */
    CrcMode_IBM     = 0,
    CrcMode_MODBUS  = 0
};

/**
 * @class CCrc16
 * @brief 16-bit CRC using the project CRCTblUDP1 / CRCTblUDP2 tables.
 *
 * Matches UDPCommThread::GetCRC (init 0, high-byte XOR table lookup).
 */
class CCrc16
{
public:
    /**
     * Compute CRC over @p data of length @p len (same as GetCRC).
     * @return 16-bit CRC (host endian; caller writes with configured byte order).
     */
    static unsigned short Compute(const unsigned char* data, std::size_t len);

    /** Backward-compatible overload; @p mode is ignored (always UDP tables). */
    static unsigned short Compute(ECrcMode /*mode*/, const unsigned char* data, std::size_t len);

    /**
     * Same algorithm as the attached UDPCommThread::GetCRC.
     * @param buffer  payload bytes (CRC field not included)
     * @param buflen  number of bytes
     */
    static int GetCRC(const char* buffer, int buflen);

    /**
     * Recompute CRC over packet[crcDataStart .. crcDataStart+crcDataLen) and
     * compare with the 2 bytes stored at crcStoreOffset.
     * @return true if the stored CRC matches.
     */
    static bool ValidatePacket(const unsigned char* packet,
                               std::size_t packetLen,
                               std::size_t crcDataStart,
                               std::size_t crcDataLen,
                               std::size_t crcStoreOffset,
                               bool bigEndian);

    /** Sanity check: deterministic vectors and ValidatePacket round-trip. */
    static bool SelfTest();
};

#endif /* UDPPACKETSIM_CRC16_H */
