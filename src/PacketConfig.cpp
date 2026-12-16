/**
 * @file PacketConfig.cpp
 * @brief Config parsing and validation.
 */
#include "PacketConfig.h"
#include "ISheetReader.h"
#include <cctype>
#include <cstdlib>
#include <cstdio>
#include <sstream>
#include <algorithm>

namespace
{
bool IeEqualsLocal(const std::string& a, const std::string& b)
{
    if (a.size() != b.size())
        return false;
    for (std::size_t i = 0; i < a.size(); ++i)
    {
        if (std::tolower(static_cast<unsigned char>(a[i])) !=
            std::tolower(static_cast<unsigned char>(b[i])))
            return false;
    }
    return true;
}

std::string ToLower(const std::string& s)
{
    std::string r = s;
    for (std::size_t i = 0; i < r.size(); ++i)
        r[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(r[i])));
    return r;
}
} /* anonymous namespace */

bool CPacketConfigLoader::IeEquals(const std::string& a, const std::string& b)
{
    return IeEqualsLocal(a, b);
}

std::string CPacketConfigLoader::Trim(const std::string& s)
{
    std::size_t b = 0;
    while (b < s.size() && std::isspace(static_cast<unsigned char>(s[b])))
        ++b;
    std::size_t e = s.size();
    while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1])))
        --e;
    return s.substr(b, e - b);
}

bool CPacketConfigLoader::ParseUInt(const std::string& s, unsigned int& out)
{
    std::string t = Trim(s);
    if (t.empty())
    {
        out = 0;
        return true;
    }
    char* endp = 0;
    unsigned long v = 0;
    if (t.size() > 2 && t[0] == '0' && (t[1] == 'x' || t[1] == 'X'))
        v = std::strtoul(t.c_str(), &endp, 16);
    else
        v = std::strtoul(t.c_str(), &endp, 10);
    if (endp == t.c_str())
        return false;
    out = static_cast<unsigned int>(v);
    return true;
}

EFieldId CPacketConfigLoader::ParseFieldId(const std::string& name)
{
    std::string n = Trim(name);
    if (IeEqualsLocal(n, "DataLength")) return FieldId_DataLength;
    if (IeEqualsLocal(n, "DestinationID") || IeEqualsLocal(n, "DestID")) return FieldId_DestinationID;
    if (IeEqualsLocal(n, "SerialNumber") || IeEqualsLocal(n, "Serial")) return FieldId_SerialNumber;
    if (IeEqualsLocal(n, "SourceID") || IeEqualsLocal(n, "SrcID")) return FieldId_SourceID;
    if (IeEqualsLocal(n, "Reserve") || IeEqualsLocal(n, "Reserved")) return FieldId_Reserve;
    if (IeEqualsLocal(n, "AppData") || IeEqualsLocal(n, "ApplicationData") || IeEqualsLocal(n, "Data"))
        return FieldId_AppData;
    if (IeEqualsLocal(n, "CRC") || IeEqualsLocal(n, "Crc")) return FieldId_CRC;
    return FieldId_Unknown;
}

EFieldMode CPacketConfigLoader::ParseFieldMode(const std::string& name)
{
    std::string n = Trim(name);
    if (IeEqualsLocal(n, "Fixed")) return FieldMode_Fixed;
    if (IeEqualsLocal(n, "Random")) return FieldMode_Random;
    if (IeEqualsLocal(n, "Counter")) return FieldMode_Counter;
    if (IeEqualsLocal(n, "Auto")) return FieldMode_Auto;
    if (IeEqualsLocal(n, "DataMap")) return FieldMode_DataMap;
    if (IeEqualsLocal(n, "Zero")) return FieldMode_Zero;
    return FieldMode_Fixed;
}

EPacketType CPacketConfigLoader::ParsePacketType(const std::string& name)
{
    if (IeEqualsLocal(Trim(name), "Display"))
        return PacketType_Display;
    return PacketType_Control;
}

EByteOrder CPacketConfigLoader::ParseByteOrder(const std::string& name)
{
    std::string n = Trim(name);
    if (IeEqualsLocal(n, "Little") || IeEqualsLocal(n, "LE") || IeEqualsLocal(n, "LittleEndian"))
        return ByteOrder_Little;
    return ByteOrder_Big;
}

ECrcMode CPacketConfigLoader::ParseCrcMode(const std::string& /*name*/)
{
    /* UI dropdown removed; always use attached UDP GetCRC tables. */
    return CrcMode_UDP;
}

ECrcCoverage CPacketConfigLoader::ParseCrcCoverage(const std::string& name)
{
    std::string n = ToLower(Trim(name));
    if (n.find("dataonly") != std::string::npos || n == "data only" || n == "data")
        return CrcCoverage_DataOnly;
    return CrcCoverage_HeaderAndData;
}

EDataLengthMeaning CPacketConfigLoader::ParseDataLengthMeaning(const std::string& name)
{
    std::string n = ToLower(Trim(name));
    if (n.find("header") != std::string::npos)
        return DataLengthMeaning_HeaderDataAndCrc;
    return DataLengthMeaning_DataOnly;
}

const char* CPacketConfigLoader::PacketTypeToString(EPacketType t)
{
    return (t == PacketType_Display) ? "Display" : "Control";
}

const char* CPacketConfigLoader::ByteOrderToString(EByteOrder o)
{
    return (o == ByteOrder_Little) ? "Little" : "Big";
}

const char* CPacketConfigLoader::FieldModeToString(EFieldMode m)
{
    switch (m)
    {
    case FieldMode_Fixed: return "Fixed";
    case FieldMode_Random: return "Random";
    case FieldMode_Counter: return "Counter";
    case FieldMode_Auto: return "Auto";
    case FieldMode_DataMap: return "DataMap";
    case FieldMode_Zero: return "Zero";
    default: return "Fixed";
    }
}

const char* CPacketConfigLoader::FieldIdToString(EFieldId id)
{
    switch (id)
    {
    case FieldId_DataLength: return "DataLength";
    case FieldId_DestinationID: return "DestinationID";
    case FieldId_SerialNumber: return "SerialNumber";
    case FieldId_SourceID: return "SourceID";
    case FieldId_Reserve: return "Reserve";
    case FieldId_AppData: return "AppData";
    case FieldId_CRC: return "CRC";
    default: return "Unknown";
    }
}

const char* CPacketConfigLoader::PayloadFaultToString(EPayloadFault f)
{
    switch (f)
    {
    case PayloadFault_BadCrc: return "BadCRC";
    case PayloadFault_Truncated: return "Truncated";
    case PayloadFault_WrongDataLength: return "WrongDataLength";
    case PayloadFault_Garbage: return "Garbage";
    case PayloadFault_Valid:
    default: return "Valid";
    }
}

const char* CPacketConfigLoader::CrcSelectToString(ECrcSelect s)
{
    return (s == CrcSelect_NotMatching) ? "NotMatching" : "Existing";
}

const char* CPacketConfigLoader::ClientAddrModeToString(EClientAddressMode m)
{
    return (m == ClientAddr_LearnFromRx) ? "LearnFromRx" : "Configured";
}

EPayloadFault CPacketConfigLoader::ParsePayloadFault(const std::string& name)
{
    std::string n = ToLower(Trim(name));
    if (n.find("bad") != std::string::npos && n.find("crc") != std::string::npos)
        return PayloadFault_BadCrc;
    if (n.find("trunc") != std::string::npos)
        return PayloadFault_Truncated;
    if (n.find("length") != std::string::npos || n.find("datalen") != std::string::npos)
        return PayloadFault_WrongDataLength;
    if (n.find("garbage") != std::string::npos || n.find("random") != std::string::npos)
        return PayloadFault_Garbage;
    return PayloadFault_Valid;
}

ECrcSelect CPacketConfigLoader::ParseCrcSelect(const std::string& name)
{
    std::string n = ToLower(Trim(name));
    if (n.find("not") != std::string::npos || n.find("mismatch") != std::string::npos
        || n.find("wrong") != std::string::npos || n == "new")
        return CrcSelect_NotMatching;
    return CrcSelect_Existing;
}

EClientAddressMode CPacketConfigLoader::ParseClientAddrMode(const std::string& name)
{
    std::string n = ToLower(Trim(name));
    if (n.find("learn") != std::string::npos || n.find("rx") != std::string::npos
        || n.find("recv") != std::string::npos)
        return ClientAddr_LearnFromRx;
    return ClientAddr_Configured;
}

void CPacketConfigLoader::ApplyPayloadFault(std::vector<unsigned char>& packet,
                                            const SPacketConfig& cfg,
                                            EPayloadFault fault)
{
    if (packet.empty() || fault == PayloadFault_Valid)
        return;

    std::size_t i;
    switch (fault)
    {
    case PayloadFault_BadCrc:
        if (cfg.crcOffset + 1 < packet.size())
        {
            packet[cfg.crcOffset] = static_cast<unsigned char>(packet[cfg.crcOffset] ^ 0xFFu);
            packet[cfg.crcOffset + 1] = static_cast<unsigned char>(packet[cfg.crcOffset + 1] ^ 0xFFu);
        }
        break;
    case PayloadFault_Truncated:
        if (packet.size() > 4)
            packet.resize(packet.size() / 2);
        else if (packet.size() > 1)
            packet.resize(1);
        break;
    case PayloadFault_WrongDataLength:
        /* Corrupt the DataLength field at offset 0 (default 2 bytes). */
        if (packet.size() >= 2)
        {
            packet[0] = 0xFF;
            packet[1] = 0xFF;
        }
        break;
    case PayloadFault_Garbage:
        for (i = 0; i < packet.size(); ++i)
            packet[i] = static_cast<unsigned char>((i * 37u + 0x5Au) & 0xFFu);
        break;
    default:
        break;
    }
}

namespace
{
int FindHeaderColumn(const SheetRow& header, const char* name)
{
    for (std::size_t i = 0; i < header.size(); ++i)
    {
        if (IeEqualsLocal(CPacketConfigLoader::Trim(header[i]), name))
            return static_cast<int>(i);
    }
    return -1;
}

std::string CellAt(const SheetRow& row, int col)
{
    if (col < 0 || col >= static_cast<int>(row.size()))
        return std::string();
    return CPacketConfigLoader::Trim(row[col]);
}
} /* anonymous */

int CPacketConfigLoader::LoadFromSheets(const std::vector<std::vector<std::string> >& network,
                                        const std::vector<std::vector<std::string> >& packetConfig,
                                        const std::vector<std::vector<std::string> >& dataMap,
                                        SPacketConfig& out,
                                        std::string& errMsg)
{
    out = SPacketConfig();

    /* ---- Network: Parameter / Value ---- */
    if (network.size() < 2)
    {
        errMsg = "Network sheet is empty or missing header.";
        return 1;
    }

    int paramCol = -1;
    int valueCol = -1;
    {
        const SheetRow& h = network[0];
        for (std::size_t i = 0; i < h.size(); ++i)
        {
            std::string c = Trim(h[i]);
            if (IeEqualsLocal(c, "Parameter") || IeEqualsLocal(c, "Name") || IeEqualsLocal(c, "Key"))
                paramCol = static_cast<int>(i);
            if (IeEqualsLocal(c, "Value"))
                valueCol = static_cast<int>(i);
        }
        if (paramCol < 0) paramCol = 0;
        if (valueCol < 0) valueCol = (h.size() > 1) ? 1 : 0;
    }

    StringMap netMap;
    for (std::size_t r = 1; r < network.size(); ++r)
    {
        std::string key = CellAt(network[r], paramCol);
        std::string val = CellAt(network[r], valueCol);
        if (key.empty())
            continue;
        netMap[ToLower(key)] = val;
    }

    if (netMap.count("destip")) out.network.destIp = netMap["destip"];
    if (netMap.count("destport"))
    {
        unsigned int v = 0;
        if (!ParseUInt(netMap["destport"], v) || v < 1 || v > 65535)
        {
            errMsg = "DestPort must be in 1..65535.";
            return 2;
        }
        out.network.destPort = static_cast<unsigned short>(v);
    }
    if (netMap.count("localport"))
    {
        unsigned int v = 0;
        ParseUInt(netMap["localport"], v);
        if (v > 65535)
        {
            errMsg = "LocalPort must be 0..65535.";
            return 3;
        }
        out.network.localPort = static_cast<unsigned short>(v);
    }
    if (netMap.count("intervalms"))
    {
        unsigned int v = 100;
        ParseUInt(netMap["intervalms"], v);
        out.network.intervalMs = (v == 0) ? 1 : v;
    }
    if (netMap.count("packetcount"))
        ParseUInt(netMap["packetcount"], out.network.packetCount);
    if (netMap.count("packettype"))
        out.network.packetType = ParsePacketType(netMap["packettype"]);
    if (netMap.count("byteorder"))
        out.network.byteOrder = ParseByteOrder(netMap["byteorder"]);
    if (netMap.count("crcmode"))
        out.network.crcMode = ParseCrcMode(netMap["crcmode"]);
    if (netMap.count("crccoverage"))
        out.network.crcCoverage = ParseCrcCoverage(netMap["crccoverage"]);
    if (netMap.count("datalengthmeaning"))
        out.network.dataLengthMeaning = ParseDataLengthMeaning(netMap["datalengthmeaning"]);
    if (netMap.count("randomseed"))
        ParseUInt(netMap["randomseed"], out.network.randomSeed);
    if (netMap.count("payloadfault") || netMap.count("faultmode") || netMap.count("integrity"))
    {
        std::string key = netMap.count("payloadfault") ? "payloadfault"
                        : (netMap.count("faultmode") ? "faultmode" : "integrity");
        out.network.payloadFault = ParsePayloadFault(netMap[key]);
    }
    if (netMap.count("crcselect") || netMap.count("crcmatch") || netMap.count("crcui"))
    {
        std::string key = netMap.count("crcselect") ? "crcselect"
                        : (netMap.count("crcmatch") ? "crcmatch" : "crcui");
        out.network.crcSelect = ParseCrcSelect(netMap[key]);
    }
    if (netMap.count("clientaddrmode") || netMap.count("clientmode"))
    {
        std::string key = netMap.count("clientaddrmode") ? "clientaddrmode" : "clientmode";
        out.network.clientAddrMode = ParseClientAddrMode(netMap[key]);
    }

    /* ---- PacketConfig ---- */
    if (packetConfig.size() < 2)
    {
        errMsg = "PacketConfig sheet is empty or missing header.";
        return 4;
    }

    const SheetRow& ph = packetConfig[0];
    int colSeq = FindHeaderColumn(ph, "Seq");
    int colField = FindHeaderColumn(ph, "Field");
    int colSection = FindHeaderColumn(ph, "Section");
    int colSize = FindHeaderColumn(ph, "Size(Bytes)");
    if (colSize < 0) colSize = FindHeaderColumn(ph, "Size");
    int colMode = FindHeaderColumn(ph, "Mode");
    int colValue = FindHeaderColumn(ph, "Value");
    int colMin = FindHeaderColumn(ph, "Min");
    int colMax = FindHeaderColumn(ph, "Max");
    int colNote = FindHeaderColumn(ph, "Note");

    if (colField < 0 || colSize < 0 || colMode < 0)
    {
        errMsg = "PacketConfig sheet requires Field, Size(Bytes), Mode columns.";
        return 5;
    }

    for (std::size_t r = 1; r < packetConfig.size(); ++r)
    {
        const SheetRow& row = packetConfig[r];
        std::string fieldName = CellAt(row, colField);
        if (fieldName.empty())
            continue;

        SPacketField f;
        f.fieldName = fieldName;
        f.fieldId = ParseFieldId(fieldName);
        {
            unsigned int tmp = 0;
            if (colSeq >= 0 && ParseUInt(CellAt(row, colSeq), tmp))
                f.seq = static_cast<int>(tmp);
            else
                f.seq = static_cast<int>(r);
        }
        if (colSection >= 0) f.section = CellAt(row, colSection);
        {
            unsigned int sz = 0;
            if (!ParseUInt(CellAt(row, colSize), sz))
            {
                errMsg = "Invalid Size(Bytes) for field " + fieldName;
                return 6;
            }
            f.sizeBytes = sz;
        }
        f.mode = ParseFieldMode(CellAt(row, colMode));
        if (colValue >= 0) ParseUInt(CellAt(row, colValue), f.fixedValue);
        if (colMin >= 0 && !CellAt(row, colMin).empty()) ParseUInt(CellAt(row, colMin), f.minValue);
        if (colMax >= 0 && !CellAt(row, colMax).empty()) ParseUInt(CellAt(row, colMax), f.maxValue);
        if (colNote >= 0) f.note = CellAt(row, colNote);

        if (f.fieldId == FieldId_DataLength || f.fieldId == FieldId_CRC)
            f.mode = FieldMode_Auto;
        if (f.fieldId == FieldId_AppData && f.mode != FieldMode_DataMap && f.mode != FieldMode_Random
            && f.mode != FieldMode_Fixed && f.mode != FieldMode_Zero)
            f.mode = FieldMode_DataMap;

        out.fields.push_back(f);
    }

    if (out.fields.empty())
    {
        errMsg = "PacketConfig sheet has no field rows.";
        return 7;
    }

    /* ---- DataMap ---- */
    if (!dataMap.empty())
    {
        const SheetRow& dh = dataMap[0];
        int cName = FindHeaderColumn(dh, "Name");
        int cOff = FindHeaderColumn(dh, "Offset");
        int cLen = FindHeaderColumn(dh, "Length");
        int cMode = FindHeaderColumn(dh, "Mode");
        int cMin = FindHeaderColumn(dh, "Min");
        int cMax = FindHeaderColumn(dh, "Max");
        int cFixed = FindHeaderColumn(dh, "FixedValue");
        int cNote = FindHeaderColumn(dh, "Note");

        for (std::size_t r = 1; r < dataMap.size(); ++r)
        {
            const SheetRow& row = dataMap[r];
            std::string name = (cName >= 0) ? CellAt(row, cName) : std::string();
            if (name.empty() && CellAt(row, cOff).empty())
                continue;

            SDataMapEntry e;
            e.name = name.empty() ? ("Entry" + Trim(CellAt(row, cOff))) : name;
            if (cOff >= 0) ParseUInt(CellAt(row, cOff), e.offset);
            if (cLen >= 0) ParseUInt(CellAt(row, cLen), e.length);
            if (cMode >= 0) e.mode = ParseFieldMode(CellAt(row, cMode));
            if (cMin >= 0 && !CellAt(row, cMin).empty()) ParseUInt(CellAt(row, cMin), e.minValue);
            if (cMax >= 0 && !CellAt(row, cMax).empty()) ParseUInt(CellAt(row, cMax), e.maxValue);
            if (cFixed >= 0) ParseUInt(CellAt(row, cFixed), e.fixedValue);
            if (cNote >= 0) e.note = CellAt(row, cNote);
            if (e.length == 0)
                continue;
            out.dataMap.push_back(e);
        }
    }

    return ValidateAndLayout(out, errMsg);
}

int CPacketConfigLoader::ValidateAndLayout(SPacketConfig& cfg, std::string& errMsg)
{
    cfg.warnings.clear();
    cfg.totalPacketSize = 0;
    cfg.appDataOffset = 0;
    cfg.appDataSize = 0;
    cfg.crcOffset = 0;

    bool hasApp = false;
    bool hasCrc = false;
    unsigned int offset = 0;

    for (std::size_t i = 0; i < cfg.fields.size(); ++i)
    {
        SPacketField& f = cfg.fields[i];
        f.offsetInPacket = offset;
        offset += f.sizeBytes;
        cfg.totalPacketSize += f.sizeBytes;

        if (f.fieldId == FieldId_AppData)
        {
            hasApp = true;
            cfg.appDataOffset = f.offsetInPacket;
            cfg.appDataSize = f.sizeBytes;
        }
        if (f.fieldId == FieldId_CRC)
        {
            hasCrc = true;
            cfg.crcOffset = f.offsetInPacket;
        }
    }

    if (!hasApp)
    {
        errMsg = "PacketConfig must include an AppData field.";
        return 10;
    }
    if (!hasCrc)
    {
        errMsg = "PacketConfig must include a CRC field.";
        return 11;
    }

    const unsigned int maxApp = (cfg.network.packetType == PacketType_Display)
                                    ? static_cast<unsigned int>(kMaxDisplayAppData)
                                    : static_cast<unsigned int>(kMaxControlAppData);

    if (cfg.appDataSize > maxApp)
    {
        char buf[256];
        std::sprintf(buf,
                     "AppData size %u exceeds maximum %u for PacketType %s.",
                     cfg.appDataSize,
                     maxApp,
                     PacketTypeToString(cfg.network.packetType));
        errMsg = buf;
        return 12;
    }

    const unsigned int maxPayload = (cfg.network.packetType == PacketType_Display)
                                        ? (12u + 1024u + 2u)
                                        : (12u + 1280u + 2u);
    if (cfg.totalPacketSize > maxPayload)
    {
        char buf[256];
        std::sprintf(buf,
                     "Total packet size %u exceeds maximum payload %u for PacketType %s.",
                     cfg.totalPacketSize,
                     maxPayload,
                     PacketTypeToString(cfg.network.packetType));
        errMsg = buf;
        return 13;
    }

    /* DataMap validation */
    for (std::size_t i = 0; i < cfg.dataMap.size(); ++i)
    {
        const SDataMapEntry& e = cfg.dataMap[i];
        if (e.offset + e.length > cfg.appDataSize)
        {
            char buf[256];
            std::sprintf(buf,
                         "DataMap '%s' Offset+Length (%u+%u) exceeds AppData size %u.",
                         e.name.c_str(), e.offset, e.length, cfg.appDataSize);
            errMsg = buf;
            return 14;
        }
    }

    /* Overlap warnings: later rows win */
    for (std::size_t i = 0; i < cfg.dataMap.size(); ++i)
    {
        for (std::size_t j = i + 1; j < cfg.dataMap.size(); ++j)
        {
            const SDataMapEntry& a = cfg.dataMap[i];
            const SDataMapEntry& b = cfg.dataMap[j];
            const unsigned int a0 = a.offset;
            const unsigned int a1 = a.offset + a.length;
            const unsigned int b0 = b.offset;
            const unsigned int b1 = b.offset + b.length;
            if (a0 < b1 && b0 < a1)
            {
                char buf[256];
                std::sprintf(buf,
                             "DataMap overlap: '%s' and '%s' (later row wins).",
                             a.name.c_str(), b.name.c_str());
                cfg.warnings.push_back(buf);
            }
        }
    }

    if (cfg.network.destIp.empty())
    {
        errMsg = "Client DestIP is empty.";
        return 15;
    }

    /* Server BIND port must be in 61440..61447 for this project. */
    if (cfg.network.localPort < SNetworkConfig::kDefaultBindPortMin
        || cfg.network.localPort > SNetworkConfig::kDefaultBindPortMax)
    {
        char buf[192];
        std::sprintf(buf,
                     "Server bind LocalPort %u must be in %u..%u (UDP server mode).",
                     static_cast<unsigned>(cfg.network.localPort),
                     static_cast<unsigned>(SNetworkConfig::kDefaultBindPortMin),
                     static_cast<unsigned>(SNetworkConfig::kDefaultBindPortMax));
        errMsg = buf;
        return 16;
    }

    errMsg.clear();
    return 0;
}
