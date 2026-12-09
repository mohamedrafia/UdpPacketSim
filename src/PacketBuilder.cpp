/**
 * @file PacketBuilder.cpp
 * @brief Packet assembly implementation.
 */
#include "PacketBuilder.h"
#include "Crc16.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <ctime>
#endif

CPacketBuilder::CPacketBuilder()
    : m_rngState(1)
{
}

CPacketBuilder::CPacketBuilder(const SPacketConfig& cfg)
    : m_rngState(1)
{
    SetConfig(cfg);
}

void CPacketBuilder::Seed(unsigned int seed)
{
    if (seed == 0)
        seed = 1;
    m_rngState = seed;
}

void CPacketBuilder::SetConfig(const SPacketConfig& cfg)
{
    m_cfg = cfg;
    m_fieldCounters.assign(cfg.fields.size(), 0);
    m_mapCounters.assign(cfg.dataMap.size(), 0);

    for (std::size_t i = 0; i < cfg.fields.size(); ++i)
    {
        if (cfg.fields[i].mode == FieldMode_Counter)
            m_fieldCounters[i] = cfg.fields[i].fixedValue;
    }
    for (std::size_t i = 0; i < cfg.dataMap.size(); ++i)
    {
        if (cfg.dataMap[i].mode == FieldMode_Counter)
            m_mapCounters[i] = cfg.dataMap[i].fixedValue;
        else
            m_mapCounters[i] = cfg.dataMap[i].counter;
    }

    unsigned int seed = cfg.network.randomSeed;
    if (seed == 0)
    {
#ifdef _WIN32
        seed = GetTickCount();
#else
        seed = static_cast<unsigned int>(std::time(0));
#endif
    }
    Seed(seed);
}

unsigned int CPacketBuilder::NextRandom()
{
    /* xorshift32 */
    unsigned int x = m_rngState;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    if (x == 0)
        x = 0xA5A5A5A5u;
    m_rngState = x;
    return x;
}

unsigned int CPacketBuilder::RandomInRange(unsigned int minV, unsigned int maxV)
{
    if (maxV < minV)
    {
        unsigned int t = minV;
        minV = maxV;
        maxV = t;
    }
    if (minV == maxV)
        return minV;
    unsigned int span = maxV - minV;
    /* avoid bias for small spans */
    return minV + (NextRandom() % (span + 1u));
}

unsigned int CPacketBuilder::ReadClamp(unsigned int value, unsigned int minV, unsigned int maxV)
{
    if (maxV < minV)
        return value;
    if (value < minV) return minV;
    if (value > maxV) return maxV;
    return value;
}

void CPacketBuilder::WriteUInt(std::vector<BYTE>& buf, unsigned int offset, unsigned int size,
                               unsigned int value, EByteOrder order)
{
    if (size == 0)
        return;
    if (offset + size > buf.size())
        return;

    unsigned int i;
    if (order == ByteOrder_Big)
    {
        for (i = 0; i < size; ++i)
        {
            unsigned int shift = (size - 1u - i) * 8u;
            buf[offset + i] = static_cast<BYTE>((value >> shift) & 0xFFu);
        }
    }
    else
    {
        for (i = 0; i < size; ++i)
        {
            buf[offset + i] = static_cast<BYTE>((value >> (i * 8u)) & 0xFFu);
        }
    }
}

void CPacketBuilder::FillBytesRandom(std::vector<BYTE>& buf, unsigned int offset, unsigned int length)
{
    unsigned int i;
    for (i = 0; i < length; ++i)
        buf[offset + i] = static_cast<BYTE>(NextRandom() & 0xFFu);
}

void CPacketBuilder::FillIntegerField(std::vector<BYTE>& buf, unsigned int offset, unsigned int length,
                                      unsigned int value, EByteOrder order)
{
    WriteUInt(buf, offset, length, value, order);
}

void CPacketBuilder::FillAppData(std::vector<BYTE>& buf, unsigned int appOff, unsigned int appSize,
                                 EByteOrder order)
{
    /* Default uncovered bytes to 0x00 */
    unsigned int i;
    for (i = 0; i < appSize; ++i)
        buf[appOff + i] = 0;

    for (std::size_t mi = 0; mi < m_cfg.dataMap.size(); ++mi)
    {
        const SDataMapEntry& e = m_cfg.dataMap[mi];
        if (e.offset + e.length > appSize)
            continue;

        const unsigned int off = appOff + e.offset;
        unsigned int value = 0;

        switch (e.mode)
        {
        case FieldMode_Zero:
            for (i = 0; i < e.length; ++i)
                buf[off + i] = 0;
            break;

        case FieldMode_Fixed:
            FillIntegerField(buf, off, (e.length <= 4) ? e.length : 4, e.fixedValue, order);
            if (e.length > 4)
            {
                /* remaining bytes zero after writing low 4 */
                for (i = 4; i < e.length; ++i)
                    buf[off + i] = 0;
            }
            break;

        case FieldMode_Counter:
        {
            unsigned int ctr = (mi < m_mapCounters.size()) ? m_mapCounters[mi] : 0;
            /* wrap by Length: mask to length bytes */
            unsigned int mask;
            if (e.length >= 4)
                mask = 0xFFFFFFFFu;
            else if (e.length == 0)
                mask = 0;
            else
                mask = (1u << (e.length * 8u)) - 1u;
            value = ctr & mask;
            value = ReadClamp(value, e.minValue, e.maxValue);
            if (e.length <= 4)
                FillIntegerField(buf, off, e.length, value, order);
            else
            {
                FillIntegerField(buf, off, 4, value, order);
                for (i = 4; i < e.length; ++i)
                    buf[off + i] = 0;
            }
            if (mi < m_mapCounters.size())
                m_mapCounters[mi] = (ctr + 1u) & mask;
            break;
        }

        case FieldMode_Random:
        default:
            if (e.length > 4)
            {
                /* fill each byte randomly 0..255 (honour min/max if both in 0..255) */
                for (i = 0; i < e.length; ++i)
                {
                    unsigned int lo = e.minValue;
                    unsigned int hi = e.maxValue;
                    if (lo > 255) lo = 0;
                    if (hi > 255) hi = 255;
                    buf[off + i] = static_cast<BYTE>(RandomInRange(lo, hi) & 0xFFu);
                }
            }
            else
            {
                value = RandomInRange(e.minValue, e.maxValue);
                FillIntegerField(buf, off, e.length, value, order);
            }
            break;
        }
    }
}

int CPacketBuilder::Build(const SPacketConfig& cfg, unsigned long serial, std::vector<BYTE>& out)
{
    m_lastError.clear();

    /* Keep network / layout from cfg but preserve our counters if same shape */
    if (m_cfg.fields.size() != cfg.fields.size() || m_cfg.dataMap.size() != cfg.dataMap.size()
        || m_cfg.appDataSize != cfg.appDataSize)
    {
        SetConfig(cfg);
    }
    else
    {
        /* update static config bits (byte order etc.) without resetting counters */
        m_cfg.network = cfg.network;
        m_cfg.fields = cfg.fields;
        m_cfg.totalPacketSize = cfg.totalPacketSize;
        m_cfg.appDataOffset = cfg.appDataOffset;
        m_cfg.appDataSize = cfg.appDataSize;
        m_cfg.crcOffset = cfg.crcOffset;
        /* dataMap mode/bounds may change — copy metadata, keep counters */
        for (std::size_t i = 0; i < cfg.dataMap.size() && i < m_cfg.dataMap.size(); ++i)
        {
            unsigned int saved = (i < m_mapCounters.size()) ? m_mapCounters[i] : 0;
            m_cfg.dataMap[i] = cfg.dataMap[i];
            m_mapCounters[i] = saved;
        }
    }

    out.assign(cfg.totalPacketSize, 0);

    const EByteOrder order = cfg.network.byteOrder;

    for (std::size_t i = 0; i < cfg.fields.size(); ++i)
    {
        const SPacketField& f = cfg.fields[i];
        const unsigned int off = f.offsetInPacket;

        switch (f.fieldId)
        {
        case FieldId_DataLength:
        {
            unsigned int dl = 0;
            if (cfg.network.dataLengthMeaning == DataLengthMeaning_HeaderDataAndCrc)
                dl = cfg.totalPacketSize;
            else
                dl = cfg.appDataSize;
            WriteUInt(out, off, f.sizeBytes, dl, order);
            break;
        }
        case FieldId_SerialNumber:
            WriteUInt(out, off, f.sizeBytes, static_cast<unsigned int>(serial), order);
            break;
        case FieldId_DestinationID:
        case FieldId_SourceID:
        case FieldId_Reserve:
            if (f.mode == FieldMode_Random)
            {
                if (f.sizeBytes > 4)
                    FillBytesRandom(out, off, f.sizeBytes);
                else
                    WriteUInt(out, off, f.sizeBytes, RandomInRange(f.minValue, f.maxValue), order);
            }
            else if (f.mode == FieldMode_Counter)
            {
                unsigned int ctr = (i < m_fieldCounters.size()) ? m_fieldCounters[i] : f.fixedValue;
                WriteUInt(out, off, f.sizeBytes, ctr, order);
                if (i < m_fieldCounters.size())
                {
                    unsigned int mask = (f.sizeBytes >= 4) ? 0xFFFFFFFFu
                                                          : ((1u << (f.sizeBytes * 8u)) - 1u);
                    m_fieldCounters[i] = (ctr + 1u) & mask;
                }
            }
            else
            {
                WriteUInt(out, off, f.sizeBytes, f.fixedValue, order);
            }
            break;
        case FieldId_AppData:
            if (f.mode == FieldMode_DataMap || f.mode == FieldMode_Zero)
                FillAppData(out, off, f.sizeBytes, order);
            else if (f.mode == FieldMode_Random)
                FillBytesRandom(out, off, f.sizeBytes);
            else if (f.mode == FieldMode_Fixed)
                WriteUInt(out, off, (f.sizeBytes <= 4) ? f.sizeBytes : 4, f.fixedValue, order);
            else
                FillAppData(out, off, f.sizeBytes, order);
            break;
        case FieldId_CRC:
            /* filled after loop */
            break;
        default:
            if (f.mode == FieldMode_Random)
                FillBytesRandom(out, off, f.sizeBytes);
            else
                WriteUInt(out, off, f.sizeBytes, f.fixedValue, order);
            break;
        }
    }

    /* CRC last */
    unsigned int crcStart = 0;
    unsigned int crcLen = 0;
    if (cfg.network.crcCoverage == CrcCoverage_DataOnly)
    {
        crcStart = cfg.appDataOffset;
        crcLen = cfg.appDataSize;
    }
    else
    {
        crcStart = 0;
        crcLen = cfg.crcOffset; /* header + data, excluding CRC field itself */
    }

    /* Always use attached UDPCommThread::GetCRC tables (CRCTblUDP1/2). */
    unsigned short crc = 0;
    if (crcLen > 0 && crcStart + crcLen <= out.size())
        crc = CCrc16::Compute(&out[crcStart], crcLen);
    else
        crc = CCrc16::Compute(0, 0);

    /* find CRC field size */
    unsigned int crcSize = 2;
    for (std::size_t i = 0; i < cfg.fields.size(); ++i)
    {
        if (cfg.fields[i].fieldId == FieldId_CRC)
        {
            crcSize = cfg.fields[i].sizeBytes;
            break;
        }
    }
    WriteUInt(out, cfg.crcOffset, crcSize, crc, order);

    /* Validate every built packet before returning (same range as Compute). */
    if (!CCrc16::ValidatePacket(&out[0], out.size(), crcStart, crcLen, cfg.crcOffset,
                                cfg.network.byteOrder == ByteOrder_Big))
    {
        m_lastError = "CRC validation failed after packet build (UDP GetCRC mismatch).";
        return 20;
    }
    return 0;
}
