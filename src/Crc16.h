/**
 * @file Crc16.h
 * @brief Table-driven CRC-16 helpers (CCITT, IBM/ARC, Modbus).
 *
 * C++98 / Win32 / MFC-compatible. No C++11 features.
 */
#ifndef UDPPACKETSIM_CRC16_H
#define UDPPACKETSIM_CRC16_H

#include <cstddef>

/** CRC algorithm selection matching the Network sheet CrcMode values. */
enum ECrcMode
{
    CrcMode_CCITT = 0,  /**< poly 0x1021, init 0xFFFF, non-reflected (CCITT-FALSE) */
    CrcMode_IBM   = 1,  /**< poly 0xA001 reflected, init 0x0000 (CRC-16/ARC) */
    CrcMode_MODBUS = 2  /**< poly 0xA001 reflected, init 0xFFFF (CRC-16/MODBUS) */
};

/**
 * @class CCrc16
 * @brief Computes 16-bit CRC over a byte buffer using a precomputed table.
 */
class CCrc16
{
public:
    /**
     * Compute CRC over @p data of length @p len using @p mode.
     * @return 16-bit CRC value (host endian; caller writes with configured byte order).
     */
    static unsigned short Compute(ECrcMode mode, const unsigned char* data, std::size_t len);

    /**
     * Built-in self-check: "123456789" must yield
     * CCITT-FALSE 0x29B1, MODBUS 0x4B37, IBM/ARC 0xBB3D.
     * @return true if all three known vectors pass.
     */
    static bool SelfTest();

private:
    static void EnsureTables();
    static unsigned short ComputeCcitt(const unsigned char* data, std::size_t len);
    static unsigned short ComputeReflected(unsigned short init,
                                           const unsigned char* data,
                                           std::size_t len);

    static unsigned short s_tableCcitt[256];
    static unsigned short s_tableReflected[256];
    static bool s_tablesReady;
};

#endif /* UDPPACKETSIM_CRC16_H */
