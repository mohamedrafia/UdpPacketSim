/**
 * @file selftest_main.cpp
 * @brief Host-side checks for UDP GetCRC, CSV load, layout, and packet build.
 */
#include "Crc16.h"
#include "CsvReader.h"
#include "PacketConfig.h"
#include "PacketBuilder.h"

#include <cstdio>
#include <cstdlib>
#include <string>

static int g_fails = 0;

static void Expect(bool cond, const char* msg)
{
    if (!cond)
    {
        std::printf("FAIL: %s\n", msg);
        ++g_fails;
    }
    else
    {
        std::printf("OK:   %s\n", msg);
    }
}

int main(int argc, char** argv)
{
    std::string configBase = "config/PacketConfig.xlsx";
    if (argc > 1)
        configBase = argv[1];

    Expect(CCrc16::SelfTest(), "UDP GetCRC self-test (tables + ValidatePacket)");

    CCsvSheetReader csv;
    std::string err;
    Expect(csv.Open(configBase, err) == 0, ("CSV Open: " + err).c_str());

    SheetGrid net, pkt, map;
    Expect(csv.ReadSheet("Network", net, err) == 0, "Read Network");
    Expect(csv.ReadSheet("PacketConfig", pkt, err) == 0, "Read PacketConfig");
    Expect(csv.ReadSheet("DataMap", map, err) == 0, "Read DataMap");

    SPacketConfig cfg;
    int rc = CPacketConfigLoader::LoadFromSheets(net, pkt, map, cfg, err);
    Expect(rc == 0, ("LoadFromSheets: " + err).c_str());

    Expect(cfg.totalPacketSize == 270, "Total size 12+256+2 = 270");
    Expect(cfg.appDataOffset == 12, "AppData starts at byte 12");
    Expect(cfg.appDataSize == 256, "AppData size 256");
    Expect(cfg.crcOffset == 268, "CRC at offset 268");

    unsigned int offDataLen = 999, offDest = 999, offSerial = 999, offSrc = 999, offRes = 999;
    for (std::size_t i = 0; i < cfg.fields.size(); ++i)
    {
        switch (cfg.fields[i].fieldId)
        {
        case FieldId_DataLength: offDataLen = cfg.fields[i].offsetInPacket; break;
        case FieldId_DestinationID: offDest = cfg.fields[i].offsetInPacket; break;
        case FieldId_SerialNumber: offSerial = cfg.fields[i].offsetInPacket; break;
        case FieldId_SourceID: offSrc = cfg.fields[i].offsetInPacket; break;
        case FieldId_Reserve: offRes = cfg.fields[i].offsetInPacket; break;
        default: break;
        }
    }
    Expect(offDataLen == 0 && offDest == 2 && offSerial == 3 && offSrc == 7 && offRes == 8,
           "Header offsets 0,2,3,7,8");
    Expect(cfg.network.payloadFault == PayloadFault_Valid, "Default PayloadFault is Valid");
    Expect(CPacketConfigLoader::PayloadShouldTransmit(PayloadFault_Valid), "Valid payload is transmitted");
    Expect(!CPacketConfigLoader::PayloadShouldTransmit(PayloadFault_BadCrc), "BadCRC payload is not transmitted");
    Expect(!CPacketConfigLoader::PayloadShouldTransmit(PayloadFault_Truncated), "Truncated payload is not transmitted");
    Expect(!CPacketConfigLoader::PayloadShouldTransmit(PayloadFault_WrongDataLength), "WrongDataLength payload is not transmitted");
    Expect(!CPacketConfigLoader::PayloadShouldTransmit(PayloadFault_Garbage), "Garbage payload is not transmitted");
    Expect(CPacketConfigLoader::ParsePayloadFault("Valid") == PayloadFault_Valid, "Parse Valid");
    Expect(CPacketConfigLoader::ParsePayloadFault("BadCRC") == PayloadFault_BadCrc, "Parse BadCRC");
    Expect(CPacketConfigLoader::ParsePayloadFault("Truncated") == PayloadFault_Truncated, "Parse Truncated");
    Expect(CPacketConfigLoader::ParsePayloadFault("WrongDataLength") == PayloadFault_WrongDataLength,
           "Parse WrongDataLength");
    Expect(CPacketConfigLoader::ParsePayloadFault("Garbage") == PayloadFault_Garbage, "Parse Garbage");

    CPacketBuilder builder(cfg);
    std::vector<BYTE> pkt1;
    Expect(builder.Build(cfg, 0, pkt1) == 0, "Build serial 0 (includes CRC validate)");
    Expect(pkt1.size() == 270, "Built packet length 270");
    Expect(pkt1[2] == 0x01, "DestinationID fixed 0x01");
    Expect(pkt1[7] == 0x02, "SourceID fixed 0x02");
    Expect(pkt1[3] == 0 && pkt1[4] == 0 && pkt1[5] == 0 && pkt1[6] == 0, "Serial 0 BE");
    Expect(pkt1[0] == 0x01 && pkt1[1] == 0x00, "DataLength 256 BE");
    Expect(pkt1[12] == 0x10, "DataMap MsgType 0x10 at app+0");
    Expect(pkt1[12 + 16] == 0xDE && pkt1[12 + 17] == 0xAD
           && pkt1[12 + 18] == 0xBE && pkt1[12 + 19] == 0xEF,
           "DataMap PayloadTag DEADBEEF");

    Expect(CCrc16::ValidatePacket(&pkt1[0], pkt1.size(), 0, cfg.crcOffset, cfg.crcOffset, true),
           "Outgoing CRC validates with UDP GetCRC");

    {
        std::vector<BYTE> validCopy = pkt1;
        CPacketConfigLoader::ApplyPayloadFault(validCopy, cfg, PayloadFault_Valid);
        Expect(validCopy.size() == pkt1.size() && validCopy[0] == pkt1[0] && validCopy[cfg.crcOffset] == pkt1[cfg.crcOffset],
               "Valid payload leaves packet unchanged");

        std::vector<BYTE> badCrc = pkt1;
        CPacketConfigLoader::ApplyPayloadFault(badCrc, cfg, PayloadFault_BadCrc);
        Expect(!CCrc16::ValidatePacket(&badCrc[0], badCrc.size(), 0, cfg.crcOffset, cfg.crcOffset, true),
               "BadCRC payload fails CRC check");

        std::vector<BYTE> trunc = pkt1;
        CPacketConfigLoader::ApplyPayloadFault(trunc, cfg, PayloadFault_Truncated);
        Expect(trunc.size() < pkt1.size() && trunc.size() > 0, "Truncated payload is shorter");

        std::vector<BYTE> wrongLen = pkt1;
        CPacketConfigLoader::ApplyPayloadFault(wrongLen, cfg, PayloadFault_WrongDataLength);
        Expect(wrongLen.size() == pkt1.size() && wrongLen[0] == 0xFF && wrongLen[1] == 0xFF,
               "WrongDataLength writes 0xFFFF");
        Expect(CCrc16::ValidatePacket(&wrongLen[0], wrongLen.size(), 0, cfg.crcOffset, cfg.crcOffset, true),
               "WrongDataLength keeps a matching CRC");

        std::vector<BYTE> garbage = pkt1;
        CPacketConfigLoader::ApplyPayloadFault(garbage, cfg, PayloadFault_Garbage);
        Expect(garbage.size() == pkt1.size() && garbage[0] != pkt1[0], "Garbage overwrites packet bytes");
    }

    std::vector<BYTE> pkt2;
    Expect(builder.Build(cfg, 1, pkt2) == 0, "Build serial 1");
    Expect(pkt2[3] == 0 && pkt2[4] == 0 && pkt2[5] == 0 && pkt2[6] == 1, "Serial 1 BE");

    SPacketConfig bad = cfg;
    for (std::size_t i = 0; i < bad.fields.size(); ++i)
    {
        if (bad.fields[i].fieldId == FieldId_AppData)
            bad.fields[i].sizeBytes = 1281;
    }
    bad.network.packetType = PacketType_Control;
    std::string err2;
    Expect(CPacketConfigLoader::ValidateAndLayout(bad, err2) != 0, "Reject Control AppData 1281");
    Expect(err2.find("1281") != std::string::npos || err2.find("1280") != std::string::npos,
           "Clear message mentions size limit");

    SPacketConfig okCtrl = cfg;
    for (std::size_t i = 0; i < okCtrl.fields.size(); ++i)
    {
        if (okCtrl.fields[i].fieldId == FieldId_AppData)
            okCtrl.fields[i].sizeBytes = 1280;
    }
    okCtrl.network.packetType = PacketType_Control;
    okCtrl.dataMap.clear();
    Expect(CPacketConfigLoader::ValidateAndLayout(okCtrl, err2) == 0, "Accept Control AppData 1280");
    Expect(okCtrl.totalPacketSize == 12 + 1280 + 2, "Control total 1294");

    SPacketConfig badDisp = cfg;
    for (std::size_t i = 0; i < badDisp.fields.size(); ++i)
    {
        if (badDisp.fields[i].fieldId == FieldId_AppData)
            badDisp.fields[i].sizeBytes = 1025;
    }
    badDisp.network.packetType = PacketType_Display;
    badDisp.dataMap.clear();
    Expect(CPacketConfigLoader::ValidateAndLayout(badDisp, err2) != 0, "Reject Display AppData 1025");

    std::printf("\n%s (%d failures)\n", g_fails ? "SELFTEST FAILED" : "SELFTEST PASSED", g_fails);
    return g_fails ? 1 : 0;
}
