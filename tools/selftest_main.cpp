/**
 * @file selftest_main.cpp
 * @brief Host-side checks for CRC, CSV load, layout, and packet build (no MFC).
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

    Expect(CCrc16::SelfTest(), "CRC vectors CCITT=0x29B1 MODBUS=0x4B37 IBM=0xBB3D");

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

    /* Header offsets: DataLength=0, DestID=2, Serial=3, Source=7, Reserve=8 */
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

    CPacketBuilder builder(cfg);
    std::vector<BYTE> pkt1;
    Expect(builder.Build(cfg, 0, pkt1) == 0, "Build serial 0");
    Expect(pkt1.size() == 270, "Built packet length 270");
    Expect(pkt1[2] == 0x01, "DestinationID fixed 0x01");
    Expect(pkt1[7] == 0x02, "SourceID fixed 0x02");
    /* Big-endian serial 0 */
    Expect(pkt1[3] == 0 && pkt1[4] == 0 && pkt1[5] == 0 && pkt1[6] == 0, "Serial 0 BE");
    /* DataLength = AppData size 256 = 0x0100 BE */
    Expect(pkt1[0] == 0x01 && pkt1[1] == 0x00, "DataLength 256 BE");
    /* DataMap MsgType at app offset 0 */
    Expect(pkt1[12] == 0x10, "DataMap MsgType 0x10 at app+0");
    /* PayloadTag 0xDEADBEEF at app+16 */
    Expect(pkt1[12 + 16] == 0xDE && pkt1[12 + 17] == 0xAD
           && pkt1[12 + 18] == 0xBE && pkt1[12 + 19] == 0xEF,
           "DataMap PayloadTag DEADBEEF");

    std::vector<BYTE> pkt2;
    Expect(builder.Build(cfg, 1, pkt2) == 0, "Build serial 1");
    Expect(pkt2[3] == 0 && pkt2[4] == 0 && pkt2[5] == 0 && pkt2[6] == 1, "Serial 1 BE");

    /* Reject Control AppData 1281 */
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

    /* Accept Control 1280 */
    SPacketConfig okCtrl = cfg;
    for (std::size_t i = 0; i < okCtrl.fields.size(); ++i)
    {
        if (okCtrl.fields[i].fieldId == FieldId_AppData)
            okCtrl.fields[i].sizeBytes = 1280;
    }
    okCtrl.network.packetType = PacketType_Control;
    okCtrl.dataMap.clear(); /* avoid Offset+Length exceeding after shrink/grow — clear maps */
    Expect(CPacketConfigLoader::ValidateAndLayout(okCtrl, err2) == 0, "Accept Control AppData 1280");
    Expect(okCtrl.totalPacketSize == 12 + 1280 + 2, "Control total 1294");

    /* Reject Display 1025 */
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
