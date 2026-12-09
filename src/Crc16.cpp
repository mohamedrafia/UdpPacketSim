/**
 * @file Crc16.cpp
 * @brief Implementation of CCrc16 table-driven CRC-16.
 */
#include "Crc16.h"
#include <cstring>

unsigned short CCrc16::s_tableCcitt[256];
unsigned short CCrc16::s_tableReflected[256];
bool CCrc16::s_tablesReady = false;

void CCrc16::EnsureTables()
{
    if (s_tablesReady)
        return;

    unsigned int i;
    unsigned int j;

    /* CCITT non-reflected poly 0x1021 */
    for (i = 0; i < 256; ++i)
    {
        unsigned short crc = static_cast<unsigned short>(i << 8);
        for (j = 0; j < 8; ++j)
        {
            if (crc & 0x8000)
                crc = static_cast<unsigned short>((crc << 1) ^ 0x1021);
            else
                crc = static_cast<unsigned short>(crc << 1);
        }
        s_tableCcitt[i] = crc;
    }

    /* Reflected poly 0xA001 (IBM / Modbus) */
    for (i = 0; i < 256; ++i)
    {
        unsigned short crc = static_cast<unsigned short>(i);
        for (j = 0; j < 8; ++j)
        {
            if (crc & 0x0001)
                crc = static_cast<unsigned short>((crc >> 1) ^ 0xA001);
            else
                crc = static_cast<unsigned short>(crc >> 1);
        }
        s_tableReflected[i] = crc;
    }

    s_tablesReady = true;
}

unsigned short CCrc16::ComputeCcitt(const unsigned char* data, std::size_t len)
{
    unsigned short crc = 0xFFFF;
    std::size_t i;
    EnsureTables();
    for (i = 0; i < len; ++i)
    {
        unsigned char idx = static_cast<unsigned char>((crc >> 8) ^ data[i]);
        crc = static_cast<unsigned short>((crc << 8) ^ s_tableCcitt[idx]);
    }
    return crc;
}

unsigned short CCrc16::ComputeReflected(unsigned short init,
                                        const unsigned char* data,
                                        std::size_t len)
{
    unsigned short crc = init;
    std::size_t i;
    EnsureTables();
    for (i = 0; i < len; ++i)
    {
        unsigned char idx = static_cast<unsigned char>(crc ^ data[i]);
        crc = static_cast<unsigned short>((crc >> 8) ^ s_tableReflected[idx]);
    }
    return crc;
}

unsigned short CCrc16::Compute(ECrcMode mode, const unsigned char* data, std::size_t len)
{
    if (data == 0 || len == 0)
    {
        if (mode == CrcMode_CCITT)
            return 0xFFFF;
        if (mode == CrcMode_MODBUS)
            return 0xFFFF;
        return 0x0000;
    }

    switch (mode)
    {
    case CrcMode_CCITT:
        return ComputeCcitt(data, len);
    case CrcMode_IBM:
        return ComputeReflected(0x0000, data, len);
    case CrcMode_MODBUS:
        return ComputeReflected(0xFFFF, data, len);
    default:
        return ComputeCcitt(data, len);
    }
}

bool CCrc16::SelfTest()
{
    static const char kVec[] = "123456789";
    const unsigned char* p = reinterpret_cast<const unsigned char*>(kVec);
    const std::size_t n = 9;

    const unsigned short ccitt = Compute(CrcMode_CCITT, p, n);
    const unsigned short modbus = Compute(CrcMode_MODBUS, p, n);
    const unsigned short ibm = Compute(CrcMode_IBM, p, n);

    return (ccitt == 0x29B1) && (modbus == 0x4B37) && (ibm == 0xBB3D);
}
