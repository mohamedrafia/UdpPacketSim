cmake_minimum_required(VERSION 3.5)
project(UdpPacketSim CXX)

# Host / CI: build a console self-test of CRC + CSV config + packet builder (no MFC).
# On Windows with MSVC + MFC, open UdpPacketSim.sln instead (or set UDPPACKETSIM_MFC=ON).

option(UDPPACKETSIM_MFC "Build the MFC dialog app (MSVC + MFC required)" OFF)

set(CORE_SOURCES
  src/Crc16.cpp
  src/PacketConfig.cpp
  src/CsvReader.cpp
  src/PacketBuilder.cpp
)

add_executable(UdpPacketSim_selftest
  tools/selftest_main.cpp
  ${CORE_SOURCES}
)
target_include_directories(UdpPacketSim_selftest PRIVATE src)
set_property(TARGET UdpPacketSim_selftest PROPERTY CXX_STANDARD 98)

if(UDPPACKETSIM_MFC AND MSVC)
  add_executable(UdpPacketSim WIN32
    src/stdafx.cpp
    src/UdpPacketSim.cpp
    src/UdpPacketSimDlg.cpp
    src/ExcelReader.cpp
    src/UdpSender.cpp
    ${CORE_SOURCES}
    UdpPacketSim.rc
  )
  target_include_directories(UdpPacketSim PRIVATE src)
  target_compile_definitions(UdpPacketSim PRIVATE _CRT_SECURE_NO_WARNINGS)
  set_property(TARGET UdpPacketSim PROPERTY CXX_STANDARD 98)
  set_target_properties(UdpPacketSim PROPERTIES
    VS_GLOBAL_UseOfMfc "Dynamic"
    COMPILE_FLAGS "/Yu\"stdafx.h\""
  )
  set_source_files_properties(src/stdafx.cpp PROPERTIES COMPILE_FLAGS "/Yc\"stdafx.h\"")
  target_link_libraries(UdpPacketSim ws2_32 ole32 oleaut32)
endif()
