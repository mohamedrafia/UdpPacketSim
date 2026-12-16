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

This simulator is the **UDP server** (`SOCK_DGRAM` + **`BIND`** on **61440..61447**). Your existing application is the **UDP client** that connects/talks to that server. The simulator then `sendto()`s valid or intentionally **invalid** payloads so you can check whether the client fails on bad data.

1. Start `UdpPacketSim.exe`
2. **Browse…** → **Load** `config/PacketConfig.xlsx`
3. Set **Bind Port** (server) to e.g. `61440`, and **Client IP/Port** to where the client receives (or use **LearnFromRx**)
4. Choose **CRC**: `Existing` (default, UDP GetCRC) or `Not matching` (wrong CRC)
5. Choose **Payload**: `Valid` / `Truncated` / `WrongDataLength` / `Garbage`
6. **Send One** or **Start** / **Stop** — the log shows bind port, client, CRC, and payload mode

| UI field | Meaning |
|----------|---------|
| **Bind Port** | Server listen/bind port for this simulator (**required** `61440`–`61447`) |
| **Client IP / Client Port** | Existing UDP client address used by `sendto` when Client addr = **Configured** |
| **Client addr** | **Configured** = use Client IP/Port; **LearnFromRx** = wait for the client’s first datagram, then reply to that peer |
| **Type** | **Control** (AppData ≤ 1280 B) or **Display** (AppData ≤ 1024 B) |
| **Byte order** | Multi-byte field endianness: **Big** / **Little** |
| **CRC** | **Existing** (default) = correct UDP GetCRC; **Not matching** = deliberately wrong CRC |
| **Payload** | **Valid** or body corruption for negative testing |
| **Count** | Packets to send then stop (`100` default; `0` = until Stop) |

```bash
python3 tools/udp_listener.py --port 50000   # optional: watch what the server sendto()s to a client port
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
