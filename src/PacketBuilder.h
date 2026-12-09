/**
 * @file PacketBuilder.h
 * @brief Builds UDP application payloads from SPacketConfig.
 */
#ifndef UDPPACKETSIM_PACKETBUILDER_H
#define UDPPACKETSIM_PACKETBUILDER_H

#include "PacketConfig.h"
#include <vector>

#ifndef BYTE
typedef unsigned char BYTE;
#endif

/**
 * @class CPacketBuilder
 * @brief Assembles APL header + AppData + CRC honouring byte order and modes.
 *
 * Serial number is supplied by the caller (increments each packet, wraps at 2^32).
 * Per-entry DataMap counters are held inside the builder (or mutated in a copy
 * of the config's dataMap list owned by the builder).
 */
class CPacketBuilder
{
public:
    CPacketBuilder();
    explicit CPacketBuilder(const SPacketConfig& cfg);

    /** Replace configuration and reset counters / PRNG. */
    void SetConfig(const SPacketConfig& cfg);

    /**
     * Build one packet into @p out.
     * @param cfg     configuration (byte order / modes); AppData size etc.
     * @param serial  32-bit serial number to write into SerialNumber field
     * @param out     resulting payload bytes
     * @return 0 on success; non-zero with message in LastError().
     */
    int Build(const SPacketConfig& cfg, unsigned long serial, std::vector<BYTE>& out);

    const std::string& LastError() const { return m_lastError; }

    /** Seed the PRNG (also done from Network.RandomSeed in SetConfig). */
    void Seed(unsigned int seed);

private:
    SPacketConfig m_cfg;
    std::vector<unsigned int> m_fieldCounters; /**< per PacketConfig Counter fields */
    std::vector<unsigned int> m_mapCounters;   /**< per DataMap Counter entries */
    unsigned int m_rngState;
    std::string m_lastError;

    unsigned int NextRandom();
    unsigned int RandomInRange(unsigned int minV, unsigned int maxV);

    void WriteUInt(std::vector<BYTE>& buf, unsigned int offset, unsigned int size,
                   unsigned int value, EByteOrder order);
    unsigned int ReadClamp(unsigned int value, unsigned int minV, unsigned int maxV);

    void FillAppData(std::vector<BYTE>& buf, unsigned int appOff, unsigned int appSize,
                     EByteOrder order);
    void FillBytesRandom(std::vector<BYTE>& buf, unsigned int offset, unsigned int length);
    void FillIntegerField(std::vector<BYTE>& buf, unsigned int offset, unsigned int length,
                          unsigned int value, EByteOrder order);
};

#endif /* UDPPACKETSIM_PACKETBUILDER_H */
