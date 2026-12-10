# UdpPacketSim

C++98 MFC dialog app that loads a packet layout from Excel (`PacketConfig.xlsx`) or CSV, builds UDP **application payloads** (APL header + AppData + CRC-16), and sends them with Winsock2.

The OS adds the IP (20 B) and UDP (8 B) headers; this tool only constructs the UDP payload.

## Requirements (Windows GUI)

- Visual Studio 2010 or later with **MFC** (shared DLL)
- Optional: Microsoft Excel (for `.xlsx` via COM late-binding). If Excel is missing, use the CSV fallback files next to the workbook.

## Build

### Visual Studio

1. Open `UdpPacketSim.sln`
2. Select **Debug|Win32** or **Release|x64**
3. Build. Post-build copies `config\*` next to the EXE.

Character set is **Unicode** (also works if you switch the project to Multi-Byte). Code avoids C++11 (`auto`, `nullptr`, range-for, lambdas, `std::thread`, `std::unique_ptr`, …).

### CMake host self-test (no MFC)

```bash
cmake -S . -B build
cmake --build build
./build/UdpPacketSim_selftest config/PacketConfig.xlsx
```

## Run

This app is a **UDP sender (client)**. Point **Dest IP** / **Dest Port** at the peer application that is already listening in UDP server/client-listen mode (default peer ports **61440..61447**).

1. Start `UdpPacketSim.exe`
2. **Browse…** to `config/PacketConfig.xlsx` (or any of the `PacketConfig_*.csv` files)
3. **Load** / **Reload**
4. Adjust Dest IP / Dest Port / Interval / Count / PacketType / Byte order if needed (UI overrides the sheet for the run). CRC always uses the fixed UDP `GetCRC` tables.
5. **Send One** or **Start** / **Stop** — the log lists each TX with destination IP:port.

Field meanings:

| UI field | Meaning |
|----------|---------|
| **Dest IP / Dest Port** | Peer address that receives datagrams (default port `61440`, usual range `61440`–`61447`) |
| **Local Port** | Port this simulator binds on before `sendto`. `0` = let the OS pick an ephemeral source port (typical when talking to a listening peer) |
| **Type** | Packet profile: **Control** (AppData ≤ 1280 B) or **Display** (AppData ≤ 1024 B) |
| **Byte order** | Endianness of multi-byte fields (DataLength, Serial, DataMap integers, CRC): **Big** = MSB first, **Little** = LSB first |
| **Count** | Packets to send then stop (`100` default; `0` = run until Stop) |

Receive / verify with Wireshark or:

```bash
python3 tools/udp_listener.py --port 61440
```

## Packet layout

| Region | Size | Notes |
|--------|------|--------|
| APL Header | 12 B | DataLength(2), DestID(1), Serial(4), SourceID(1), Reserve(4) |
| AppData | ≤1280 Control / ≤1024 Display | Filled from DataMap (uncovered bytes `0x00`) |
| CRC | 2 B | Fixed UDP `GetCRC` (`CRCTblUDP1`/`CRCTblUDP2`); coverage Header+Data or DataOnly |

Default sample config builds **270** bytes (`12 + 256 + 2`). Header field offsets: `0, 2, 3, 7, 8`; AppData at `12`; CRC last 2 bytes.

## Excel sheets

- **Network** — Parameter/Value: DestIP, DestPort, LocalPort, IntervalMs, PacketCount, PacketType, ByteOrder, CrcMode (ignored; fixed UDP GetCRC), CrcCoverage, DataLengthMeaning, RandomSeed
- **PacketConfig** — Seq, Field, Section, Size(Bytes), Mode, Value, Min, Max, Note
- **DataMap** — Name, Offset, Length, Mode, Min, Max, FixedValue, Note (offset relative to AppData)

Parsing is by **column/field header names** (case-insensitive), not fixed cell addresses.

CSV fallback (same folder as the chosen path):

- `PacketConfig_Network.csv`
- `PacketConfig_PacketConfig.csv`
- `PacketConfig_DataMap.csv`

## Code map

| File | Role |
|------|------|
| `UdpPacketSimDlg.*` | UI |
| `PacketConfig.*` | Structs + validation |
| `ExcelReader.*` | COM late-binding `ISheetReader` |
| `CsvReader.*` | CSV `ISheetReader` |
| `PacketBuilder.*` | Payload assembly + PRNG/counters |
| `Crc16.*` | Fixed UDP `GetCRC` (CRCTblUDP1/2) + per-packet validation |
| `UdpSender.*` | Winsock2 + worker thread (`_beginthreadex`, stop event) |

## Assumptions

1. Sample `config/PacketConfig.xlsx` matches the acceptance layout (AppData **256**). The original upload was not present in this environment, so the workbook was recreated from the stated schema.
2. Excel automation uses late-bound `Excel.Application` (no Office type library import). Excel must be installed for `.xlsx`; otherwise CSV is used.
3. MFC is linked as a **shared DLL**. Target Windows Vista+ (`_WIN32_WINNT=0x0600`).
4. `inet_addr` is used for IPv4 only (as specified).
5. Serial number is a 32-bit counter wrapping at `2^32`; worker UI updates use `PostMessage(WM_APP_*)` only.
6. Debug builds call `_CrtDumpMemoryLeaks` after the modal dialog returns.
