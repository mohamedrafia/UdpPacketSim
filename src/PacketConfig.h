/**
 * @file PacketConfig.h
 * @brief Configuration data structures and validation for UdpPacketSim.
 *
 * C++98. Prefer std::vector / std::string / std::map. No exceptions across
 * thread boundaries; validation returns error codes and messages.
 */
#ifndef UDPPACKETSIM_PACKETCONFIG_H
#define UDPPACKETSIM_PACKETCONFIG_H

#include <string>
#include <vector>
#include <map>
#include "Crc16.h"

/** Packet type from Network!PacketType. */
enum EPacketType
{
    PacketType_Control = 0, /**< App data max 1280 bytes */
    PacketType_Display = 1  /**< App data max 1024 bytes */
};

/** Multi-byte field endianness. */
enum EByteOrder
{
    ByteOrder_Big    = 0,
    ByteOrder_Little = 1
};

/** Which bytes are covered by the CRC. */
enum ECrcCoverage
{
    CrcCoverage_HeaderAndData = 0,
    CrcCoverage_DataOnly      = 1
};

/** How DataLength is computed. */
enum EDataLengthMeaning
{
    DataLengthMeaning_DataOnly         = 0, /**< = AppData size */
    DataLengthMeaning_HeaderDataAndCrc = 1  /**< = total payload size */
};

/**
 * Outgoing payload integrity (UI dropdown). Valid is the default.
 */
enum EPayloadFault
{
    PayloadFault_Valid           = 0, /**< Correct layout + CRC */
    PayloadFault_BadCrc          = 1, /**< Flip CRC bytes after build */
    PayloadFault_Truncated       = 2, /**< Send only part of the packet */
    PayloadFault_WrongDataLength = 3, /**< Corrupt DataLength field */
    PayloadFault_Garbage         = 4  /**< Replace body with patterned bytes */
};

/** Field fill mode from PacketConfig / DataMap sheets. */
enum EFieldMode
{
    FieldMode_Fixed   = 0,
    FieldMode_Random  = 1,
    FieldMode_Counter = 2,
    FieldMode_Auto    = 3,
    FieldMode_DataMap = 4,
    FieldMode_Zero    = 5
};

/** Logical field identity. */
enum EFieldId
{
    FieldId_DataLength    = 0,
    FieldId_DestinationID = 1,
    FieldId_SerialNumber  = 2,
    FieldId_SourceID      = 3,
    FieldId_Reserve       = 4,
    FieldId_AppData       = 5,
    FieldId_CRC           = 6,
    FieldId_Unknown       = 99
};

/** Maximum sizes (UDP payload application data portion). */
enum
{
    kMaxControlAppData = 1280,
    kMaxDisplayAppData = 1024,
    kAplHeaderSizeDefault = 12,
    kCrcSizeDefault = 2
};

/**
 * @struct SNetworkConfig
 * @brief Values from the Network sheet (Parameter/Value table).
 */
struct SNetworkConfig
{
    std::string destIp;
    unsigned short destPort;
    unsigned short localPort;   /**< 0 = any */
    unsigned int intervalMs;
    unsigned int packetCount;   /**< 0 = infinite */
    EPacketType packetType;
    EByteOrder byteOrder;
    ECrcMode crcMode;
    ECrcCoverage crcCoverage;
    EDataLengthMeaning dataLengthMeaning;
    unsigned int randomSeed;    /**< 0 = use GetTickCount / time */
    EPayloadFault payloadFault; /**< Valid (default) or intentional bad payload */

    SNetworkConfig()
        : destIp("127.0.0.1")
        , destPort(9000)
        , localPort(0)
        , intervalMs(100)
        , packetCount(0)
        , packetType(PacketType_Control)
        , byteOrder(ByteOrder_Big)
        , crcMode(CrcMode_UDP)
        , crcCoverage(CrcCoverage_HeaderAndData)
        , dataLengthMeaning(DataLengthMeaning_DataOnly)
        , randomSeed(0)
        , payloadFault(PayloadFault_Valid)
    {
    }
};

/**
 * @struct SPacketField
 * @brief One row from the PacketConfig sheet.
 */
struct SPacketField
{
    int seq;
    std::string fieldName;
    EFieldId fieldId;
    std::string section;
    unsigned int sizeBytes;
    EFieldMode mode;
    unsigned int fixedValue; /**< parsed from Value when Mode=Fixed/Counter start */
    unsigned int minValue;
    unsigned int maxValue;
    std::string note;
    unsigned int offsetInPacket; /**< filled by ComputeLayout */

    SPacketField()
        : seq(0)
        , fieldId(FieldId_Unknown)
        , sizeBytes(0)
        , mode(FieldMode_Fixed)
        , fixedValue(0)
        , minValue(0)
        , maxValue(0xFFFFFFFF)
        , offsetInPacket(0)
    {
    }
};

/**
 * @struct SDataMapEntry
 * @brief One row from the DataMap sheet (offsets relative to AppData start).
 */
struct SDataMapEntry
{
    std::string name;
    unsigned int offset;
    unsigned int length;
    EFieldMode mode;
    unsigned int minValue;
    unsigned int maxValue;
    unsigned int fixedValue;
    std::string note;
    unsigned int counter; /**< runtime state; not loaded from sheet */

    SDataMapEntry()
        : offset(0)
        , length(0)
        , mode(FieldMode_Zero)
        , minValue(0)
        , maxValue(255)
        , fixedValue(0)
        , counter(0)
    {
    }
};

typedef std::vector<SPacketField> PacketFieldList;
typedef std::vector<SDataMapEntry> DataMapList;
typedef std::map<std::string, std::string> StringMap;

/**
 * @struct SPacketConfig
 * @brief Full loaded configuration used by CPacketBuilder and the UI.
 */
struct SPacketConfig
{
    SNetworkConfig network;
    PacketFieldList fields;
    DataMapList dataMap;
    unsigned int totalPacketSize; /**< sum of field sizes */
    unsigned int appDataOffset;
    unsigned int appDataSize;
    unsigned int crcOffset;
    std::vector<std::string> warnings; /**< e.g. overlapping DataMap rows */

    SPacketConfig()
        : totalPacketSize(0)
        , appDataOffset(0)
        , appDataSize(0)
        , crcOffset(0)
    {
    }
};

typedef SPacketConfig CPacketConfig; /**< alias required by the brief */

/**
 * @class CPacketConfigLoader
 * @brief Parses sheet grids (by header names) into SPacketConfig and validates.
 */
class CPacketConfigLoader
{
public:
    /**
     * Parse three sheet grids into @p out.
     * Grids are row-major; row 0 is the header row for PacketConfig/DataMap,
     * and Parameter/Value for Network.
     * @return 0 on success; non-zero on error with message in @p errMsg.
     */
    static int LoadFromSheets(const std::vector<std::vector<std::string> >& network,
                              const std::vector<std::vector<std::string> >& packetConfig,
                              const std::vector<std::vector<std::string> >& dataMap,
                              SPacketConfig& out,
                              std::string& errMsg);

    /** Recompute offsets and validate sizes after UI edits. */
    static int ValidateAndLayout(SPacketConfig& cfg, std::string& errMsg);

    /** Case-insensitive string compare. */
    static bool IeEquals(const std::string& a, const std::string& b);

    /** Trim whitespace. */
    static std::string Trim(const std::string& s);

    /** Parse decimal or 0x hex integer. */
    static bool ParseUInt(const std::string& s, unsigned int& out);

    static EFieldId ParseFieldId(const std::string& name);
    static EFieldMode ParseFieldMode(const std::string& name);
    static EPacketType ParsePacketType(const std::string& name);
    static EByteOrder ParseByteOrder(const std::string& name);
    static ECrcMode ParseCrcMode(const std::string& name);
    static ECrcCoverage ParseCrcCoverage(const std::string& name);
    static EDataLengthMeaning ParseDataLengthMeaning(const std::string& name);

    static const char* PacketTypeToString(EPacketType t);
    static const char* ByteOrderToString(EByteOrder o);
    static const char* FieldModeToString(EFieldMode m);
    static const char* FieldIdToString(EFieldId id);
    static const char* PayloadFaultToString(EPayloadFault f);
    static EPayloadFault ParsePayloadFault(const std::string& name);

    /** Apply intentional corruption after a valid packet is built. */
    static void ApplyPayloadFault(std::vector<unsigned char>& packet,
                                  const SPacketConfig& cfg,
                                  EPayloadFault fault);

    /**
     * SCIXL K5D marks the EI link up when any UDP datagram longer than 2 bytes
     * arrives, even if CRC later fails. Only Valid payloads are transmitted.
     */
    static bool PayloadShouldTransmit(EPayloadFault fault);
};

#endif /* UDPPACKETSIM_PACKETCONFIG_H */
