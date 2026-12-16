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
 * CRC field behaviour after build (UI dropdown; Existing is default).
 */
enum ECrcSelect
{
    CrcSelect_Existing    = 0, /**< Keep correct UDP GetCRC (matches peer) */
    CrcSelect_NotMatching = 1  /**< Deliberately wrong CRC (client should fail) */
};

/**
 * Payload integrity for negative testing against a UDP client.
 * Valid = normal packet; other modes deliberately corrupt the datagram.
 * CRC mismatch is controlled separately by ECrcSelect (not BadCRC).
 */
enum EPayloadFault
{
    PayloadFault_Valid           = 0, /**< Correct layout */
    PayloadFault_BadCrc          = 1, /**< Legacy: flip CRC (prefer CrcSelect_NotMatching) */
    PayloadFault_Truncated       = 2, /**< Send only part of the packet */
    PayloadFault_WrongDataLength = 3, /**< Corrupt DataLength field */
    PayloadFault_Garbage         = 4  /**< Replace body with random bytes */
};

/** How the server learns the client address to sendto(). */
enum EClientAddressMode
{
    ClientAddr_Configured = 0, /**< Use DestIP:DestPort from UI/config */
    ClientAddr_LearnFromRx = 1 /**< BIND, wait for first client datagram, then reply */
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
    std::string destIp;             /**< Client IP (sendto target when Configured) */
    unsigned short destPort;        /**< Client UDP port */
    unsigned short localPort;       /**< Server BIND port (required; 61440..61447) */
    unsigned int intervalMs;
    unsigned int packetCount;       /**< 0 = infinite */
    EPacketType packetType;
    EByteOrder byteOrder;
    ECrcMode crcMode;
    ECrcSelect crcSelect;           /**< Existing (default) or Not matching */
    ECrcCoverage crcCoverage;
    EDataLengthMeaning dataLengthMeaning;
    unsigned int randomSeed;        /**< 0 = use GetTickCount / time */
    EPayloadFault payloadFault;     /**< Valid or intentional body corruption */
    EClientAddressMode clientAddrMode;

    /** This simulator BINDs as UDP server on these ports. */
    enum
    {
        kDefaultBindPortMin = 61440,
        kDefaultBindPortMax = 61447,
        kDefaultBindPort    = 61440,
        kDefaultClientPort  = 50000,
        kDefaultPacketCount = 100
    };

    /** Kept as aliases for older call sites / warnings. */
    enum
    {
        kDefaultDestPortMin = kDefaultBindPortMin,
        kDefaultDestPortMax = kDefaultBindPortMax,
        kDefaultDestPort    = kDefaultBindPort
    };

    SNetworkConfig()
        : destIp("127.0.0.1")
        , destPort(static_cast<unsigned short>(kDefaultClientPort))
        , localPort(static_cast<unsigned short>(kDefaultBindPort))
        , intervalMs(100)
        , packetCount(kDefaultPacketCount)
        , packetType(PacketType_Control)
        , byteOrder(ByteOrder_Big)
        , crcMode(CrcMode_UDP)
        , crcSelect(CrcSelect_Existing)
        , crcCoverage(CrcCoverage_HeaderAndData)
        , dataLengthMeaning(DataLengthMeaning_DataOnly)
        , randomSeed(0)
        , payloadFault(PayloadFault_Valid)
        , clientAddrMode(ClientAddr_Configured)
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
    static const char* CrcSelectToString(ECrcSelect s);
    static const char* ClientAddrModeToString(EClientAddressMode m);
    static EPayloadFault ParsePayloadFault(const std::string& name);
    static ECrcSelect ParseCrcSelect(const std::string& name);
    static EClientAddressMode ParseClientAddrMode(const std::string& name);

    /**
     * Apply intentional corruption for negative testing.
     * @return short label of the fault applied (for logs).
     */
    static void ApplyPayloadFault(std::vector<unsigned char>& packet,
                                  const SPacketConfig& cfg,
                                  EPayloadFault fault);
};

#endif /* UDPPACKETSIM_PACKETCONFIG_H */
