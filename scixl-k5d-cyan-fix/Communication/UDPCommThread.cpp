/*************************************************************************************
$File Name: UDPCommThread.cpp
$
Description:
This class is used to send and receive the data through UDP communication
$
Copyright� -2009 All Rights Reserved. TVM Signalling Transportation & Systems Pvt Ltd,
Bangalore.This computer program is the sole property of TVM Signalling Transportation
&  Systems Pvt Ltd, Bangalore. No part of the program may be copied or reproduced or
redistributed in any manner without written consent from the proprietor.
$
CVS Version ID: 1.1
$
Program Revision Information:
[04]	-	28-12-2026	-	Fix to Keep the SCIXL Application in Cyan when Invalid data, Bad CRC, Wrong data and Garbage values are sent by any simulator through wire in UDP.
[03]	-	Code Review		-	11-12-2026	-	Per-cycle / per-bit InfoLog trace changed to DebugLog (written only when
											[APPLICATION LOG] Level=DEBUG); bit name lookups skipped unless DEBUG;
											NULL checks in the bit name helpers and Run(); exception guard around
											each communication cycle; RAII lock in PublishIndication().
[02]	-	Mahendran J.	-	30-09-2025	-	DCR 45: Extended EI communication support from a single port to 8 ports.
[01]	-	Sumita B		-	08-06-23	-	Added code to implement time correction feature.
[00]	-	Sumita B  		-	02-01-23	-	Initial Design

***********************************************************************************/

#include "UDPCommThread.h"
#include <iostream>
#include <limits.h>
#include <fstream>
#include <winsock2.h>
#include "../Event/EventManager.h"
#include "../EIK5BM/ReadDPRAMConfig.h"
#include "../Configuration/ConfigurationItem.h"
#include "../SCIXL/SCIXLApp.h"
#include "../include/SCIXLLogger.h"
#include "../include/SCIXLExceptionHandler.h"	// 11-12-2026 Code Review
#include<sys/utime.h>

#define SIO_UDP_CONNRESET _WSAIOW(IOC_VENDOR, 12)
#define BUFLEN 1500
#define RECV_DATA 11
#define SEND_DATA 12
#define STARTPOS 7
#define ONEBYTE 8
#define ID_SEND_TIMER 7000

//#define K5D_INDICATION_PORT_BYTES 1024 // 10-10-2026
#define K5D_INDICATION_PORT_BYTES 1294	// 10-10-2026

#define K5D_SELECT_TIMEOUT_USEC 50
#define K5D_ERR_SOCKET 0
#define K5D_ERR_BIND 1
#define K5D_ERR_SELECT 2
#define K5D_ERR_RECV 3
#define K5D_ERR_SEND 4
#define K5D_ERR_CRC 5
#define K5D_ERR_IOCTL 6

namespace
{
	// 11-12-2026 Code Review: scoped EnterCriticalSection/LeaveCriticalSection.
	class CommThreadLockGuard
	{
	public:
		explicit CommThreadLockGuard(CRITICAL_SECTION& rCs) : _rCs(rCs) { ::EnterCriticalSection(&_rCs); }
		~CommThreadLockGuard() { ::LeaveCriticalSection(&_rCs); }
	private:
		CRITICAL_SECTION& _rCs;
		CommThreadLockGuard(const CommThreadLockGuard&);
		CommThreadLockGuard& operator=(const CommThreadLockGuard&);
	};
}

 //#define _TESTING_UDP_DATA_ // Comment while releasing // Only for debugging and fixing issues.

UINT CRCTblUDP[256] =
{
0x0000, 0x1021, 0x2042, 0x3063, 0x4084, 0x50a5, 0x60c6, 0x70e7,
0x8108, 0x9129, 0xa14a, 0xb16b, 0xc18c, 0xd1ad, 0xe1ce, 0xf1ef,
0x1231, 0x0210, 0x3273, 0x2252, 0x52b5, 0x4294, 0x72f7, 0x62d6,
0x9339, 0x8318, 0xb37b, 0xa35a, 0xd3bd, 0xc39c, 0xf3ff, 0xe3de,
0x2462, 0x3443, 0x0420, 0x1401, 0x64e6, 0x74c7, 0x44a4, 0x5485,
0xa56a, 0xb54b, 0x8528, 0x9509, 0xe5ee, 0xf5cf, 0xc5ac, 0xd58d,
0x3653, 0x2672, 0x1611, 0x0630, 0x76d7, 0x66f6, 0x5695, 0x46b4,
0xb75b, 0xa77a, 0x9719, 0x8738, 0xf7df, 0xe7fe, 0xd79d, 0xc7bc,
0x48c4, 0x58e5, 0x6886, 0x78a7, 0x0840, 0x1861, 0x2802, 0x3823,
0xc9cc, 0xd9ed, 0xe98e, 0xf9af, 0x8948, 0x9969, 0xa90a, 0xb92b,
0x5af5, 0x4ad4, 0x7ab7, 0x6a96, 0x1a71, 0x0a50, 0x3a33, 0x2a12,
0xdbfd, 0xcbdc, 0xfbbf, 0xeb9e, 0x9b79, 0x8b58, 0xbb3b, 0xab1a,
0x6ca6, 0x7c87, 0x4ce4, 0x5cc5, 0x2c22, 0x3c03, 0x0c60, 0x1c41,
0xedae, 0xfd8f, 0xcdec, 0xddcd, 0xad2a, 0xbd0b, 0x8d68, 0x9d49,
0x7e97, 0x6eb6, 0x5ed5, 0x4ef4, 0x3e13, 0x2e32, 0x1e51, 0x0e70,
0xff9f, 0xefbe, 0xdfdd, 0xcffc, 0xbf1b, 0xaf3a, 0x9f59, 0x8f78,
0x9188, 0x81a9, 0xb1ca, 0xa1eb, 0xd10c, 0xc12d, 0xf14e, 0xe16f,
0x1080, 0x00a1, 0x30c2, 0x20e3, 0x5004, 0x4025, 0x7046, 0x6067,
0x83b9, 0x9398, 0xa3fb, 0xb3da, 0xc33d, 0xd31c, 0xe37f, 0xf35e,
0x02b1, 0x1290, 0x22f3, 0x32d2, 0x4235, 0x5214, 0x6277, 0x7256,
0xb5ea, 0xa5cb, 0x95a8, 0x8589, 0xf56e, 0xe54f, 0xd52c, 0xc50d,
0x34e2, 0x24c3, 0x14a0, 0x0481, 0x7466, 0x6447, 0x5424, 0x4405,
0xa7db, 0xb7fa, 0x8799, 0x97b8, 0xe75f, 0xf77e, 0xc71d, 0xd73c,
0x26d3, 0x36f2, 0x0691, 0x16b0, 0x6657, 0x7676, 0x4615, 0x5634,
0xd94c, 0xc96d, 0xf90e, 0xe92f, 0x99c8, 0x89e9, 0xb98a, 0xa9ab,
0x5844, 0x4865, 0x7806, 0x6827, 0x18c0, 0x08e1, 0x3882, 0x28a3,
0xcb7d, 0xdb5c, 0xeb3f, 0xfb1e, 0x8bf9, 0x9bd8, 0xabbb, 0xbb9a,
0x4a75, 0x5a54, 0x6a37, 0x7a16, 0x0af1, 0x1ad0, 0x2ab3, 0x3a92,
0xfd2e, 0xed0f, 0xdd6c, 0xcd4d, 0xbdaa, 0xad8b, 0x9de8, 0x8dc9,
0x7c26, 0x6c07, 0x5c64, 0x4c45, 0x3ca2, 0x2c83, 0x1ce0, 0x0cc1,
0xef1f, 0xff3e, 0xcf5d, 0xdf7c, 0xaf9b, 0xbfba, 0x8fd9, 0x9ff8,
0x6e17, 0x7e36, 0x4e55, 0x5e74, 0x2e93, 0x3eb2, 0x0ed1, 0x1ef0
};

UCHAR CRCTblUDP1[256] =
{
			   0x78,0xF1,0x6A,0xE3,0x5C,0xD5,0x4E,0xC7,
			   0x30,0xB9,0x22,0xAB,0x14,0x9D,0x06,0x8F,
			   0xF9,0x70,0xEB,0x62,0xDD,0x54,0xCF,0x46,
			   0xB1,0x38,0xA3,0x2A,0x95,0x1C,0x87,0x0E,
			   0x7A,0xF3,0x68,0xE1,0x5E,0xD7,0x4C,0xC5,
			   0x32,0xBB,0x20,0xA9,0x16,0x9F,0x04,0x8D,
			   0xFB,0x72,0xE9,0x60,0xDF,0x56,0xCD,0x44,
			   0xB3,0x3A,0xA1,0x28,0x97,0x1E,0x85,0x0C,
			   0x7C,0xF5,0x6E,0xE7,0x58,0xD1,0x4A,0xC3,
			   0x34,0xBD,0x26,0xAF,0x10,0x99,0x02,0x8B,
			   0xFD,0x74,0xEF,0x66,0xD9,0x50,0xCB,0x42,
			   0xB5,0x3C,0xA7,0x2E,0x91,0x18,0x83,0x0A,
			   0x7E,0xF7,0x6C,0xE5,0x5A,0xD3,0x48,0xC1,
			   0x36,0xBF,0x24,0xAD,0x12,0x9B,0x00,0x89,
			   0xFF,0x76,0xED,0x64,0xDB,0x52,0xC9,0x40,
			   0xB7,0x3E,0xA5,0x2C,0x93,0x1A,0x81,0x08,
			   0x70,0xF9,0x62,0xEB,0x54,0xDD,0x46,0xCF,
			   0x38,0xB1,0x2A,0xA3,0x1C,0x95,0x0E,0x87,
			   0xF1,0x78,0xE3,0x6A,0xD5,0x5C,0xC7,0x4E,
			   0xB9,0x30,0xAB,0x22,0x9D,0x14,0x8F,0x06,
			   0x72,0xFB,0x60,0xE9,0x56,0xDF,0x44,0xCD,
			   0x3A,0xB3,0x28,0xA1,0x1E,0x97,0x0C,0x85,
			   0xF3,0x7A,0xE1,0x68,0xD7,0x5E,0xC5,0x4C,
			   0xBB,0x32,0xA9,0x20,0x9F,0x16,0x8D,0x04,
			   0x74,0xFD,0x66,0xEF,0x50,0xD9,0x42,0xCB,
			   0x3C,0xB5,0x2E,0xA7,0x18,0x91,0x0A,0x83,
			   0xF5,0x7C,0xE7,0x6E,0xD1,0x58,0xC3,0x4A,
			   0xBD,0x34,0xAF,0x26,0x99,0x10,0x8B,0x02,
			   0x76,0xFF,0x64,0xED,0x52,0xDB,0x40,0xC9,
			   0x3E,0xB7,0x2C,0xA5,0x1A,0x93,0x08,0x81,
			   0xF7,0x7E,0xE5,0x6C,0xD3,0x5A,0xC1,0x48,
			   0xBF,0x36,0xAD,0x24,0x9B,0x12,0x89,0x00
};
UCHAR CRCTblUDP2[256] =
{
				0xF0,0xE1,0xD3,0xC2,0xB6,0xA7,0x95,0x84,
				0x7C,0x6D,0x5F,0x4E,0x3A,0x2B,0x19,0x08,
				0xE0,0xF1,0xC3,0xD2,0xA6,0xB7,0x85,0x94,
				0x6C,0x7D,0x4F,0x5E,0x2A,0x3B,0x09,0x18,
				0xD1,0xC0,0xF2,0xE3,0x97,0x86,0xB4,0xA5,
				0x5D,0x4C,0x7E,0x6F,0x1B,0x0A,0x38,0x29,
				0xC1,0xD0,0xE2,0xF3,0x87,0x96,0xA4,0xB5,
				0x4D,0x5C,0x6E,0x7F,0x0B,0x1A,0x28,0x39,
				0xB2,0xA3,0x91,0x80,0xF4,0xE5,0xD7,0xC6,
				0x3E,0x2F,0x1D,0x0C,0x78,0x69,0x5B,0x4A,
				0xA2,0xB3,0x81,0x90,0xE4,0xF5,0xC7,0xD6,
				0x2E,0x3F,0x0D,0x1C,0x68,0x79,0x4B,0x5A,
				0x93,0x82,0xB0,0xA1,0xD5,0xC4,0xF6,0xE7,
				0x1F,0x0E,0x3C,0x2D,0x59,0x48,0x7A,0x6B,
				0x83,0x92,0xA0,0xB1,0xC5,0xD4,0xE6,0xF7,
				0x0F,0x1E,0x2C,0x3D,0x49,0x58,0x6A,0x7B,
				0x74,0x65,0x57,0x46,0x32,0x23,0x11,0x00,
				0xF8,0xE9,0xDB,0xCA,0xBE,0xAF,0x9D,0x8C,
				0x64,0x75,0x47,0x56,0x22,0x33,0x01,0x10,
				0xE8,0xF9,0xCB,0xDA,0xAE,0xBF,0x8D,0x9C,
				0x55,0x44,0x76,0x67,0x13,0x02,0x30,0x21,
				0xD9,0xC8,0xFA,0xEB,0x9F,0x8E,0xBC,0xAD,
				0x45,0x54,0x66,0x77,0x03,0x12,0x20,0x31,
				0xC9,0xD8,0xEA,0xFB,0x8F,0x9E,0xAC,0xBD,
				0x36,0x27,0x15,0x04,0x70,0x61,0x53,0x42,
				0xBA,0xAB,0x99,0x88,0xFC,0xED,0xDF,0xCE,
				0x26,0x37,0x05,0x14,0x60,0x71,0x43,0x52,
				0xAA,0xBB,0x89,0x98,0xEC,0xFD,0xCF,0xDE,
				0x17,0x06,0x34,0x25,0x51,0x40,0x72,0x63,
				0x9B,0x8A,0xB8,0xA9,0xDD,0xCC,0xFE,0xEF,
				0x07,0x16,0x24,0x35,0x41,0x50,0x62,0x73,
				0x8B,0x9A,0xA8,0xB9,0xCD,0xDC,0xEE,0xFF
};
IMPLEMENT_DYNCREATE(UDPCommThread, CWinThread)
BEGIN_MESSAGE_MAP(UDPCommThread, CWinThread)
END_MESSAGE_MAP()

// Constructors
UDPCommThread::UDPCommThread()
{
    _ieinumber = 0;
    _soureportnum = 0;
    _destportnum = 0;
    _sequencenum = 0;
    isCommLoopRunning = true;
    isComEstablished = false;
    controlbitsize = 0;
    nControladdr = 0;
    bSys1linkfail = false;
    bSys2linkfail = false;
    commCmd = RECV_DATA;
    _comThreadHandle = NULL;
    _comThreadID = 0;
    bvalsendrecv1 = false;
    bvalsendrecv2 = false;
    cardNum = 0;
    linkFailureCntEI1 = 0;
    linkFailureCntEI2 = 0;
    linkStatus = false;
    _comManager = CommunicationBoardManager::GetInstance();
    board = NULL;
    indicationstaddr = 0;
    indicationendaddr = -1;
    indicationstaddr1 = 0;
    indicationendaddr1 = -1;
    indicaaddr = 0;
    indicationsize = 0;
    indicaaddr1 = 0;
    indicationsize1 = 0;
    _vducommand = 0;
    memset(message, 0, sizeof(message));
    memset(_commandlist, 0, sizeof(_commandlist));
    memset(_sendcommandlist, 0, sizeof(_sendcommandlist));
    memset(_rxMessage, 0, sizeof(_rxMessage));
    _csCommThreadInitialized = false;
    InitializeCriticalSection(&csCommThread);
    _csCommThreadInitialized = true;
    ResetK5DSockets();
}

UDPCommThread::UDPCommThread(int eiconnection)
{
    _ieinumber = eiconnection;
    _soureportnum = 0;
    _destportnum = 0;
    _sequencenum = 0;
    isCommLoopRunning = true;
    isComEstablished = false;
    controlbitsize = 0;
    nControladdr = 0;
    bSys1linkfail = false;
    bSys2linkfail = false;
    commCmd = RECV_DATA;
    _comThreadHandle = NULL;
    _comThreadID = 0;
    bvalsendrecv1 = false;
    bvalsendrecv2 = false;
    cardNum = 0;
    linkFailureCntEI1 = 0;
    linkFailureCntEI2 = 0;
    linkStatus = false;
    _comManager = CommunicationBoardManager::GetInstance();
    board = NULL;
    indicationstaddr = 0;
    indicationendaddr = -1;
    indicationstaddr1 = 0;
    indicationendaddr1 = -1;
    indicaaddr = 0;
    indicationsize = 0;
    indicaaddr1 = 0;
    indicationsize1 = 0;
    _vducommand = 0;
    memset(message, 0, sizeof(message));
    memset(_commandlist, 0, sizeof(_commandlist));
    memset(_sendcommandlist, 0, sizeof(_sendcommandlist));
    memset(_rxMessage, 0, sizeof(_rxMessage));
    _csCommThreadInitialized = false;
    InitializeCriticalSection(&csCommThread);
    _csCommThreadInitialized = true;
    ResetK5DSockets();

	DisplayAllControlBitNames(); // 29-10-2026
	DisplayAllIndicationBitNames(); // 29-10-2026
}

// Destructor: the owner must request stop and wait for the CWinThread to exit
// before destroying this object. Run()/ExitInstance() close sockets first.
// This method clears local state only; it does not transmit an EI reset command.
UDPCommThread::~UDPCommThread()
{
    isCommLoopRunning = false;
    isComEstablished = false;

	// Clear local buffers only; this does not change EI command state.
	memset(_commandlist, 0, sizeof(_commandlist));
	memset(_sendcommandlist, 0, sizeof(_sendcommandlist));
	_vducommand = 0;
	memset(message, 0, sizeof(message));
	memset(_rxMessage, 0, sizeof(_rxMessage));
	_indicationInfoLst.clear();

	SendUDPData(0, 1);
	SendUDPData(1, 1);

    // Defensive, idempotent cleanup for objects whose Run() never started.
    // Normal shutdown closes sockets in Run()/ExitInstance() after the loop exits.
    CloseK5DSocket(0);
    CloseK5DSocket(1);


    if (_csCommThreadInitialized)
    {
        DeleteCriticalSection(&csCommThread);
        _csCommThreadInitialized = false;
    }

    // Winsock lifetime is expected to be managed by the application-level
    // startup/shutdown policy. Do not call WSACleanup here without confirming
    // whether other SCIXL components still use Winsock.
}

BOOL UDPCommThread::InitInstance()
{
	return TRUE;
}

int UDPCommThread::ExitInstance()
{
    // Run() has returned, so its receive/send loop no longer uses the sockets.
    // Close both socket groups before the thread object is destroyed.
    isCommLoopRunning = false;
    isComEstablished = false;
    CloseK5DSocket(0);
    CloseK5DSocket(1);
    return CWinThread::ExitInstance();
}
INT UDPCommThread::CalculateIndicationStartAddress(
	INT indicaaddr,
	INT indicationsize)
{
	const INT portBytes = K5D_INDICATION_PORT_BYTES;
	const INT payloadStart = 12;
	const INT crcBytes = 2;
	//const INT crcBytes = 2 + 1; // 29-10-2026
	const INT payloadBytes = portBytes - payloadStart - crcBytes;
	const INT totalPorts = 8;

	if (indicaaddr < 0 || indicationsize < 0 || indicationsize == INT_MAX ||
		payloadBytes <= 0)
	{
		return -1;
	}

	const INT port0 = indicaaddr / payloadBytes;
	const INT inPort = indicaaddr % payloadBytes;
	if (port0 < 0 || port0 >= totalPorts)
	{
		return -1;
	}

	const INT startAddress = port0 * portBytes + payloadStart + inPort;
	const INT totalSize = indicationsize + 1;
	const INT firstPortEnd = (port0 + 1) * portBytes - crcBytes - 1;
	const INT firstCapacity = firstPortEnd - startAddress + 1;
	const INT remaining = totalSize - firstCapacity;

	// This helper supports the same one- or two-consecutive-port contract as Run().
	if (totalSize - 1 > INT_MAX - startAddress)
	{
		return -1;
	}
	if (totalSize > firstCapacity)
	{
		if (port0 + 1 >= totalPorts)
		{
			return -1;
		}
		const INT nextPortStart = (port0 + 1) * portBytes + payloadStart;
		const INT nextPortEnd = (port0 + 2) * portBytes - crcBytes - 1;
		const INT nextCapacity = nextPortEnd - nextPortStart + 1;
		if (remaining > nextCapacity)
		{
			return -1;
		}
	}

	return startAddress;
}

bool UDPCommThread::IsRangeOnPort(INT rangeStart, INT rangeEnd, int portIndex) const
{
	if (portIndex < 1 || portIndex > 8 || rangeStart < 0 || rangeStart > rangeEnd)
	{
		return false;
	}

	const INT portStart = (portIndex - 1) * K5D_INDICATION_PORT_BYTES;
	const INT portEnd = portStart + K5D_INDICATION_PORT_BYTES - 1;
	return rangeStart <= portEnd && rangeEnd >= portStart;
}

bool UDPCommThread::IndicationUsesPort(int portIndex) const
{
	const bool range1Valid =
		indicationstaddr >= 0 && indicationstaddr <= indicationendaddr;
	const bool range2Valid =
		indicationstaddr1 > 0 && indicationstaddr1 <= indicationendaddr1;

	return (range1Valid && IsRangeOnPort(indicationstaddr, indicationendaddr, portIndex)) ||
		(range2Valid && IsRangeOnPort(indicationstaddr1, indicationendaddr1, portIndex));
}

/****************************************************************************************
Method Name: Run
Description: This method will start Run
Arguments : void
Returns: int
*****************************************************************************************/
int UDPCommThread::Run()
{
	SetStationAddr(1);

	EventManager::GetInstance()->PostMessage(Event::SYSTEM1_FAILURE);
	EventManager::GetInstance()->PostMessage(Event::SYSTEM2_FAILURE);
	board = _comManager->GetCommunicationBoard(cardNum);
	// 11-12-2026 Code Review: board was dereferenced without a NULL check.
	if (board == NULL)
	{
		SCIXLLogger::ErrorLog("[UDP] Communication board %d not found. EI%d communication thread not started.", cardNum, _ieinumber + 1);
		return 0;
	}
	INT size = board->GetIndicationBitLstSize() + 1; // 29-10-2026
	string indicationaddr = ConfigurationItem::GetInstance()->GetIndicationAddress();//Get Indication address from card address config
	INT indicaaddr = ConvertStringToIntValue(indicationaddr);
	INT indicationsize = ConfigurationItem::GetInstance()->GetIndicationSize();//Get Indication size from card address config
	controlbitsize = ConfigurationItem::GetInstance()->GetControlSize();//Get Control bit size from card address config

	// 07-10-2026
	string strControladdr = ConfigurationItem::GetInstance()->GetControlAddress();
	nControladdr = ConvertStringToIntValue(strControladdr);
	// End of Update // 07-10-2026
	// K5D MULTIPORT indication range calculation.
// Supports:
// 1. All indication data on port 1.
// 2. All indication data on any one of ports 1-8.
// 3. Indication data split across two consecutive ports.

	const INT portBytes = K5D_INDICATION_PORT_BYTES;
	const INT headerBytes = 12;
	const INT crcBytes = 2;
	//const INT crcBytes = 2 + 1; // 29-10-2026
	const INT totalPorts = 8;

	const INT payloadBytes = portBytes - headerBytes - crcBytes;
	const INT totalIndicationSize = indicationsize + 1;

	// Reset both ranges before calculating.
	indicationstaddr = 0;
	indicationendaddr = -1;
	indicationstaddr1 = 0;
	indicationendaddr1 = -1;

	bool validRange = true;

	if (portBytes <= 0 ||
		payloadBytes <= 0 ||
		indicaaddr < 0 ||
		indicationsize < 0 ||
		indicationsize == INT_MAX ||
		totalIndicationSize <= 0)
	{
		validRange = false;

		SCIXLLogger::ErrorLog(
			"[K5D_RANGE] Invalid input. Address=%d Size=%d "
			"PortBytes=%d PayloadBytes=%d",
			indicaaddr, indicationsize, portBytes, payloadBytes);
	}
	else
	{
		// Convert payload-space offset into a port and offset
		// within that port's payload.
		const INT startPort0 = indicaaddr / payloadBytes;
		const INT offsetInPort = indicaaddr % payloadBytes;

		if (startPort0 < 0 || startPort0 >= totalPorts)
		{
			validRange = false;

			SCIXLLogger::ErrorLog(
				"[K5D_RANGE] Start address exceeds port 8. "
				"Address=%d PortIndex=%d",
				indicaaddr, startPort0 + 1);
		}
		else
		{
			// Absolute index in the concatenated packet layout.
			indicationstaddr =
				startPort0 * portBytes + headerBytes + offsetInPort;

			// Available payload bytes in the first port.
			const INT firstPortCapacity = payloadBytes - offsetInPort;
			const INT firstRangeSize =
				(totalIndicationSize < firstPortCapacity)
				? totalIndicationSize
				: firstPortCapacity;

			indicationendaddr =
				indicationstaddr + firstRangeSize - 1;

			// Does the indication range continue into the next port?
			const INT remaining =
				totalIndicationSize - firstRangeSize;

			if (remaining > 0)
			{
				const INT nextPort0 = startPort0 + 1;

				if (nextPort0 >= totalPorts ||
					remaining > payloadBytes)
				{
					validRange = false;

					SCIXLLogger::ErrorLog(
						"[K5D_RANGE] Indication data exceeds "
						"two consecutive ports. StartPort=%d "
						"Remaining=%d PayloadCapacity=%d",
						startPort0 + 1, remaining, payloadBytes);
				}
				else
				{
					// Continue at the next port's payload start.
					indicationstaddr1 =
						nextPort0 * portBytes + headerBytes;

					indicationendaddr1 =
						indicationstaddr1 + remaining - 1;
				}
			}
		}
	}

	if (!validRange)
	{
		indicationstaddr = 0;
		indicationendaddr = -1;
		indicationstaddr1 = 0;
		indicationendaddr1 = -1;
	}

	SCIXLLogger::InfoLog(
		"[K5D_RANGE] Valid=%d Address=%d Size=%d "
		"Range1=%d-%d=%d bytes Range2=%d-%d=%d bytes",
		validRange ? 1 : 0,
		indicaaddr,
		totalIndicationSize,
		indicationstaddr,
		indicationendaddr,
		indicationendaddr - indicationstaddr,
		indicationstaddr1,
		indicationendaddr1,
		indicationendaddr1 - indicationstaddr1);


	// K5D-MULTIPORT: indication bytes are mapped across 8 ports. Out of range is logged and not decoded.
	if (indicationstaddr < 0 || indicationendaddr >= (8 * K5D_INDICATION_PORT_BYTES))
	{
		SCIXLLogger::ErrorLog("K5D indication range %d-%d exceeds %d bytes across 8 ports.", indicationstaddr, indicationendaddr, 8 * K5D_INDICATION_PORT_BYTES);
	}

	int status = 0;
	status = InitUDPConnection();
	commCmd = RECV_DATA;
	bool isSendOk = false;
	bool isRecvOk = false;
	bool isSendRecvOk1 = false;
	bool isSendRecvOk2 = false;
	HANDLE hr[2] = { NULL, NULL };
	hr[0] = CreateEvent((LPSECURITY_ATTRIBUTES)0, FALSE, FALSE, (LPCTSTR)"Read");
	hr[1] = CreateEvent((LPSECURITY_ATTRIBUTES)0, FALSE, FALSE, (LPCTSTR)"Write");
	// 16-12-2026 Code Review: Remove/comment for disabling HandleWatch diagnostics as this
	// should not go in Release build.
	if (hr[0] != NULL) { SCIXLLogger::NoteHandleWatch(SCIXLLogger::HW_EVENT_CREATE); }
	if (hr[1] != NULL) { SCIXLLogger::NoteHandleWatch(SCIXLLogger::HW_EVENT_CREATE); }
	if (hr[0] == NULL || hr[1] == NULL)
	{
		SCIXLLogger::ErrorLog(
			"[UDP_SHUTDOWN] Failed to create communication events. Error=%lu.",
			GetLastError());
		if (hr[0] != NULL) { CloseHandle(hr[0]); SCIXLLogger::NoteHandleWatch(SCIXLLogger::HW_EVENT_CLOSE); }
		if (hr[1] != NULL) { CloseHandle(hr[1]); SCIXLLogger::NoteHandleWatch(SCIXLLogger::HW_EVENT_CLOSE); }
		CloseK5DSocket(_ieinumber);
		return 0;
	}

	DWORD dwRet;
	int comfaillink = 0;
	while (isCommLoopRunning)
	{
		if (isComEstablished == false)
		{
			TRACE("initializing communication.....\n");

			if (isComEstablished)
			{
				TRACE("communication established\n");
				commCmd = RECV_DATA;
			}

		}

		SetEvent(hr[0]);
		while (isComEstablished && isCommLoopRunning)
		{
			// 11-12-2026 Code Review: an exception in one cycle used to end the thread (and the
			// process) without any trace. It is now logged and the next cycle continues. A failed
			// cycle counts as a receive timeout (ReportCycleFailure) so the link is still declared
			// failed (SYSTEMx_FAILURE) and never shown as healthy while cycles keep failing.
			bool cycleOk = false;
			try
			{
				switch (commCmd)
				{
				case SEND_DATA:
					isSendRecvOk2 = SendUDPData(_ieinumber, 1);
					commCmd = RECV_DATA;
					break;
				case RECV_DATA:
					Sleep(200);
					// K5D-MULTIPORT: one select covers every configured RX port.
					ReceiveUDPData(_ieinumber, 1, bvalsendrecv1);
					break;
				}
				cycleOk = true;
			}
			SCIXL_CATCH_ALL("UDPCommThread::Run communication cycle")
			if (!cycleOk)
			{
				ReportCycleFailure(_ieinumber, bvalsendrecv1);
			}

		}
		CloseK5DSocket(_ieinumber);

		Sleep(5);
	}

    // Final socket cleanup after the outer communication loop exits.
    CloseK5DSocket(0);
    CloseK5DSocket(1);

    // Release Run-local event handles after communication has stopped.
    if (hr[0] != NULL)
    {
        CloseHandle(hr[0]);
		SCIXLLogger::NoteHandleWatch(SCIXLLogger::HW_EVENT_CLOSE);
        hr[0] = NULL;
    }
    if (hr[1] != NULL)
    {
        CloseHandle(hr[1]);
		SCIXLLogger::NoteHandleWatch(SCIXLLogger::HW_EVENT_CLOSE);
        hr[1] = NULL;
    }

	return 1;
}

/****************************************************************************************
Method Name: InitUDPConnection
Description: This method Initializes UDP Connection
Arguments : void
Returns: int
*****************************************************************************************/
int UDPCommThread::InitUDPConnection()
{
	WSADATA wsa;
	isComEstablished = true;
	printf("Initialising Winsock...");
	if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0)
	{
		SCIXLLogger::ErrorLog("[UDP] WSAStartup failed. Error=%d. Application exits.", WSAGetLastError()); // 11-12-2026 Code Review
		SCIXLLogger::Shutdown();
		printf("Failed. Error Code: %d", WSAGetLastError());
		isComEstablished = false;
		exit(0);
	}

	printf("Initialised.\n");
	SetUDPIPAddrandPortnum(_ieinumber);
	return isComEstablished;

}
/****************************************************************************************
Method Name: SetUDPIPAddrandPortnum
Description: This method Sets UDP IP address and port number
Arguments : int
Returns: void
*****************************************************************************************/
void UDPCommThread::SetUDPIPAddrandPortnum(int einum)
{
	if (!isComEstablished)
	{
		return;
	}

	SOCKET* socks[8];
	sockaddr_in* addrs[8];
	if (einum == 0)
	{
		socks[0] = &server_socket_1; addrs[0] = &server_1;
		socks[1] = &server_socket_2; addrs[1] = &server_2;
		socks[2] = &server_socket_3; addrs[2] = &server_3;
		socks[3] = &server_socket_4; addrs[3] = &server_4;
		socks[4] = &server_socket_5; addrs[4] = &server_5;
		socks[5] = &server_socket_6; addrs[5] = &server_6;
		socks[6] = &server_socket_7; addrs[6] = &server_7;
		socks[7] = &server_socket_8; addrs[7] = &server_8;
	}
	else
	{
		socks[0] = &sys2_server_socket_1; addrs[0] = &sys2_server_1;
		socks[1] = &sys2_server_socket_2; addrs[1] = &sys2_server_2;
		socks[2] = &sys2_server_socket_3; addrs[2] = &sys2_server_3;
		socks[3] = &sys2_server_socket_4; addrs[3] = &sys2_server_4;
		socks[4] = &sys2_server_socket_5; addrs[4] = &sys2_server_5;
		socks[5] = &sys2_server_socket_6; addrs[5] = &sys2_server_6;
		socks[6] = &sys2_server_socket_7; addrs[6] = &sys2_server_7;
		socks[7] = &sys2_server_socket_8; addrs[7] = &sys2_server_8;
	}

	// K5D-MULTIPORT: one RX socket and one sockaddr_in per configured port. Port 0 stays closed.
	for (int portIndex = 1; portIndex <= 8; portIndex++)
	{
		int portnum = GetConfiguredRxPort(einum, portIndex);
		if (!InitializeUDPReceiveSocket(*socks[portIndex - 1], *addrs[portIndex - 1], portnum, einum, portIndex))
		{
			CloseK5DSocket(einum);
			isComEstablished = false;
			return;
		}
	}

	if (einum == 0)
	{
		CloseOneK5DSocket(server_socket_send);
		if ((server_socket_send = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP)) == INVALID_SOCKET)
		{
			LogK5DError(einum, 1, K5D_ERR_SOCKET, "tx socket");
			CloseK5DSocket(einum);
			isComEstablished = false;
			return;
		}
		// 17-12-2026 Code Review: Remove/comment for disabling HandleWatch diagnostics as this
		// should not go in Release build.
		SCIXLLogger::NoteHandleWatch(SCIXLLogger::HW_SOCKET_OPEN);
		string ipaddress1 = ConfigurationItem::GetInstance()->GetPrimaryIPAddressK5D();
		int portnum1 = ConfigurationItem::GetInstance()->GetTxPrimaryPortNumber();
		memset(&remoteserver_1, 0, sizeof(remoteserver_1));
		remoteserver_1.sin_family = AF_INET;
		remoteserver_1.sin_addr.s_addr = inet_addr(ipaddress1.c_str());
		remoteserver_1.sin_port = htons(portnum1);

		memset(&server_send, 0, sizeof(server_send));
		server_send.sin_family = AF_INET;
		server_send.sin_addr.s_addr = INADDR_ANY;
		server_send.sin_port = htons(portnum1);

		if (bind(server_socket_send, (sockaddr*)&server_send, sizeof(server_send)) == SOCKET_ERROR)
		{
			LogK5DError(einum, 1, K5D_ERR_BIND, "tx bind");
			CloseK5DSocket(einum);
			isComEstablished = false;
			return;
		}
	}
	else
	{
		CloseOneK5DSocket(sys2_server_socket_send);
		if ((sys2_server_socket_send = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP)) == INVALID_SOCKET)
		{
			LogK5DError(einum, 1, K5D_ERR_SOCKET, "tx socket");
			CloseK5DSocket(einum);
			isComEstablished = false;
			return;
		}
		// 17-12-2026 Code Review: Remove/comment for disabling HandleWatch diagnostics as this
		// should not go in Release build.
		SCIXLLogger::NoteHandleWatch(SCIXLLogger::HW_SOCKET_OPEN);
		string ipaddress2 = ConfigurationItem::GetInstance()->GetSecondaryIPAddressK5D();
		int portnum2 = ConfigurationItem::GetInstance()->GetTxSecondaryPortNumber();
		memset(&sys2_remoteserver_1, 0, sizeof(sys2_remoteserver_1));
		sys2_remoteserver_1.sin_family = AF_INET;
		sys2_remoteserver_1.sin_addr.s_addr = inet_addr(ipaddress2.c_str());
		sys2_remoteserver_1.sin_port = htons(portnum2);

		memset(&sys2_server_send, 0, sizeof(sys2_server_send));
		sys2_server_send.sin_family = AF_INET;
		sys2_server_send.sin_addr.s_addr = INADDR_ANY;
		sys2_server_send.sin_port = htons(portnum2);

		if (bind(sys2_server_socket_send, (sockaddr*)&sys2_server_send, sizeof(sys2_server_send)) == SOCKET_ERROR)
		{
			LogK5DError(einum, 1, K5D_ERR_BIND, "tx bind");
			CloseK5DSocket(einum);
			isComEstablished = false;
			return;
		}
	}
}

/****************************************************************************************
Method Name: ReceiveUDPData
Description: Receives UDP data from configured RX sockets.
Arguments: int, int, bool&
Returns: int
*****************************************************************************************/
int UDPCommThread::ReceiveUDPData(
	int einum,
	int destportnum,
	bool& isendrecvOk1)
{
	// K5D-MULTIPORT:
	// Check all eight configured RX sockets in one receive cycle.
	// destportnum is retained for compatibility with existing call sites.
	(void)destportnum;

	// 11-12-2026 Code Review: this function runs every 200 ms. All of its trace lines
	// (about 15 per cycle) were InfoLog and were written unconditionally, which grew the
	// VDU log continuously. They are now DebugLog and are written only when SCIXL.ini
	// [APPLICATION LOG] Level=DEBUG. Real failures still go through LogK5DError (ERROR,
	// throttled) and ErrorLog.
	SCIXLLogger::DebugLog(
		"ReceiveUDPData -> Start. einum: %d destportnum: %d.",
		einum, destportnum);

	SOCKET* socks[8];
	int systemIndex = 0;

	if (einum == 0)
	{
		socks[0] = &server_socket_1;
		socks[1] = &server_socket_2;
		socks[2] = &server_socket_3;
		socks[3] = &server_socket_4;
		socks[4] = &server_socket_5;
		socks[5] = &server_socket_6;
		socks[6] = &server_socket_7;
		socks[7] = &server_socket_8;
		systemIndex = 0;
	}
	else
	{
		socks[0] = &sys2_server_socket_1;
		socks[1] = &sys2_server_socket_2;
		socks[2] = &sys2_server_socket_3;
		socks[3] = &sys2_server_socket_4;
		socks[4] = &sys2_server_socket_5;
		socks[5] = &sys2_server_socket_6;
		socks[6] = &sys2_server_socket_7;
		socks[7] = &sys2_server_socket_8;
		systemIndex = 1;
	}

	// 28-10-2026 FIX:
	// _indicationInfoLst is a std::map<INT, bool>, not a vector.
	// Do not use resize(). Decodedata() must populate valid board
	// indication indices using the configured indication mapping.

	if (_indicationInfoLst.empty() && board != NULL)
	{
		const INT indicationBitCount =
			board->GetIndicationBitLstSize() + 1; // 29-10-2026

		if (indicationBitCount > 0)
		{
			SCIXLLogger::DebugLog(
				"ReceiveUDPData -> Indication map is empty. "
				"Board indication bits: %d. Decodedata() will populate "
				"the map using valid indication indices.",
				indicationBitCount);
		}
	}

	fd_set readfds;
	timeval timeout;

	FD_ZERO(&readfds);

	int readyCount = 0;

	for (int portIndex = 1; portIndex <= 8; ++portIndex)
	{
		if (*socks[portIndex - 1] != INVALID_SOCKET)
		{
			FD_SET(*socks[portIndex - 1], &readfds);
			++readyCount;

			SCIXLLogger::DebugLog(
				"ReceiveUDPData -> RX socket available. EI: %d PortIndex: %d Socket: %u.",
				einum,
				portIndex,
				static_cast<unsigned int>(*socks[portIndex - 1]));
		}
		else
		{
			SCIXLLogger::DebugLog(
				"ReceiveUDPData -> RX socket INVALID_SOCKET. EI: %d PortIndex: %d.",
				einum, portIndex);
		}
	}

	SCIXLLogger::DebugLog(
		"ReceiveUDPData -> Valid RX sockets: %d.",
		readyCount);

	int ret = 0;
	bool indicationDecoded = false;
	bool anyData = false;
	bool receivedInvalidPacket = false; // 28-12-2026
	bool timedOut = false;

	if (readyCount > 0)
	{
		timeout.tv_sec = 0;
		timeout.tv_usec = K5D_SELECT_TIMEOUT_USEC;

		int sel = select(0, &readfds, 0, 0, &timeout);

		SCIXLLogger::DebugLog(
			"ReceiveUDPData -> select result: %d.",
			sel);

		if (sel == SOCKET_ERROR)
		{
			SCIXLLogger::DebugLog(
				"ReceiveUDPData -> select failed. WSA error: %d.",
				WSAGetLastError());

			LogK5DError(einum, 1, K5D_ERR_SELECT, "select");
		}
		else if (sel > 0)
		{
			ClearK5DError(einum, 1, K5D_ERR_SELECT);

			for (int portIndex = 1; portIndex <= 8; ++portIndex)
			{
				SOCKET sock = *socks[portIndex - 1];

				if (sock == INVALID_SOCKET ||
					!FD_ISSET(sock, &readfds))
				{
					continue;
				}

				SCIXLLogger::DebugLog(
					"UDP RESPONSE -> Data available. EI: %d RX port index: %d.",
					einum, portIndex);

				sockaddr_in fromAddr;
				memset(&fromAddr, 0, sizeof(fromAddr));

				int slen = sizeof(fromAddr);

				ret = recvfrom(
					sock,
					_rxMessage[portIndex - 1],
					BUFLEN,
					0,
					(sockaddr*)&fromAddr,
					&slen);

				if (ret == SOCKET_ERROR || ret <= 2)
				{
					SCIXLLogger::DebugLog(
						"UDP RESPONSE -> recvfrom failed or packet too short. "
						"EI: %d RX port index: %d Return: %d WSA error: %d.",
						einum,
						portIndex,
						ret,
						(ret == SOCKET_ERROR) ? WSAGetLastError() : 0);

					LogK5DError(
						einum,
						portIndex,
						K5D_ERR_RECV,
						"recvfrom");

					continue;
				}

				ClearK5DError(einum, portIndex, K5D_ERR_RECV);

				// Log the local UDP port.
				sockaddr_in localAddr;
				memset(&localAddr, 0, sizeof(localAddr));

				int localAddrLen = sizeof(localAddr);
				int localPort = 0;

				if (getsockname(
					sock,
					(sockaddr*)&localAddr,
					&localAddrLen) == 0)
				{
					localPort = ntohs(localAddr.sin_port);
				}

				// Log the remote client IP and port.
				const unsigned long sourceIP =
					ntohl(fromAddr.sin_addr.s_addr);

				SCIXLLogger::DebugLog(
					"UDP RESPONSE -> EI: %d RX index: %d Local port: %d "
					"Remote IP: %lu.%lu.%lu.%lu Remote port: %d "
					"Bytes received: %d.",
					einum,
					portIndex,
					localPort,
					(sourceIP >> 24) & 0xFF,
					(sourceIP >> 16) & 0xFF,
					(sourceIP >> 8) & 0xFF,
					sourceIP & 0xFF,
					ntohs(fromAddr.sin_port),
					ret);

				//// Log every byte of the received packet.
				//for (int i = 0; i < ret; ++i)
				//{
				//	if ((unsigned char)_rxMessage[portIndex - 1][i] != 0x0)
				//		SCIXLLogger::DebugLog(
				//			"UDP RESPONSE -> EI: %d RX port: %d Byte[%d]: 0x%02X.",
				//			einum,
				//			portIndex,
				//			i,
				//			(unsigned char)_rxMessage[portIndex - 1][i]);
				//}

#ifdef _TESTING_UDP_DATA_
				{
					char debugMsg[512] = { 0 };

					sprintf(
						debugMsg,
						"[K5D RX] EI=%d RX-Index=%d "
						"LocalUDPPort=%d "
						"RemoteIP=%lu.%lu.%lu.%lu "
						"RemoteUDPPort=%u "
						"BytesReceived=%d\n",
						einum + 1,
						portIndex,
						localPort,
						(sourceIP >> 24) & 0xFF,
						(sourceIP >> 16) & 0xFF,
						(sourceIP >> 8) & 0xFF,
						sourceIP & 0xFF,
						static_cast<unsigned int>(
							ntohs(fromAddr.sin_port)),
						ret);

					OutputDebugStringA(debugMsg);
			}
#endif // _TESTING_UDP_DATA_

				// 28-12-2026
				// Fix to Keep the SCIXL Application in Cyan when Invalid data, Bad CRC, Wrong data and Garbage values are sent by any simulator through wire in UDP.
				// A datagram longer than 2 bytes is not treated as communication until
				// length, DataLength, and CRC all pass. Bad CRC, truncated, wrong data
				// length, and garbage packets are discarded here.
				if (!IsAcceptableIndicationPacket(_rxMessage[portIndex - 1], ret))
				{
					receivedInvalidPacket = true;
					SCIXLLogger::DebugLog(
						"UDP RESPONSE -> Invalid packet discarded. EI: %d RX port: %d Bytes: %d.",
						einum,
						portIndex,
						ret);
					continue;
				}

				anyData = true;

				const bool crcValid =
					ValidateCRC(_rxMessage[portIndex - 1], ret);

				SCIXLLogger::DebugLog(
					"UDP RESPONSE -> CRC validation: %s. EI: %d RX port: %d Bytes: %d.",
					crcValid ? "PASSED" : "FAILED",
					einum,
					portIndex,
					ret);

				if (crcValid)
				{
					ClearK5DError(einum, portIndex, K5D_ERR_CRC);

					// Use the same range membership logic as Decodedata().
					const INT portStart =
						(portIndex - 1) * K5D_INDICATION_PORT_BYTES;

					const INT portEnd =
						portStart + K5D_INDICATION_PORT_BYTES - 1;

					const bool range1Valid =
						indicationstaddr >= 0 &&
						indicationstaddr <= indicationendaddr;

					const bool range2Valid =
						indicationstaddr1 > 0 &&
						indicationstaddr1 <= indicationendaddr1;

					const bool range1UsesPort =
						range1Valid &&
						indicationstaddr <= portEnd &&
						indicationendaddr >= portStart;

					const bool range2UsesPort =
						range2Valid &&
						indicationstaddr1 <= portEnd &&
						indicationendaddr1 >= portStart;

					SCIXLLogger::DebugLog(
						"UDP RESPONSE -> EI=%d RXPort=%d "
						"PortRange=%d-%d "
						"Range1=%d-%d Valid=%d Match=%d "
						"Range2=%d-%d Valid=%d Match=%d.",
						einum,
						portIndex,
						portStart,
						portEnd,
						indicationstaddr,
						indicationendaddr,
						range1Valid ? 1 : 0,
						range1UsesPort ? 1 : 0,
						indicationstaddr1,
						indicationendaddr1,
						range2Valid ? 1 : 0,
						range2UsesPort ? 1 : 0);

					if (range1UsesPort || range2UsesPort)
					{
#ifdef _TESTING_UDP_DATA_
						{
							std::ostringstream oss;

							oss << "[K5D INDICATION RX]"
								<< " EI=" << (einum + 1)
								<< " Port=" << portIndex
								<< " Size=" << ret
								<< " Range1="
								<< (range1UsesPort ? "YES" : "NO")
								<< " Range2="
								<< (range2UsesPort ? "YES" : "NO");

							OutputDebugStringA(oss.str().c_str());
							OutputDebugStringA("\n");
				}
#endif // _TESTING_UDP_DATA_

						SCIXLLogger::DebugLog(
							"UDP RESPONSE -> Calling Decodedata. EI: %d RX port: %d Bytes: %d.",
							einum, portIndex, ret);

						const INT indicationBytes = indicationendaddr - indicationstaddr + 1;

						if (indicationBytes <= 0)
						{
							SCIXLLogger::ErrorLog(
								"Invalid indication size. Start=%d End=%d.",
								indicationstaddr,
								indicationendaddr);
							break;
						}


						Decodedata(
							portIndex,
							_rxMessage[portIndex - 1],
							ret);

						indicationDecoded = true;

						SCIXLLogger::DebugLog(
							"UDP RESPONSE -> Decodedata completed. EI: %d RX port: %d.",
							einum, portIndex);
		}
					else
					{
						SCIXLLogger::DebugLog(
							"UDP RESPONSE -> CRC passed, but indication range "
							"does not match RX port. EI: %d RX port: %d.",
							einum, portIndex);
					}
	}
				else
				{
					LogK5DError(
						einum,
						portIndex,
						K5D_ERR_CRC,
						"CRC");
				}
}
		}
		else
		{
			timedOut = true;

			SCIXLLogger::DebugLog(
				"ReceiveUDPData -> select timed out. EI: %d Timeout: %d microseconds.",
				einum, K5D_SELECT_TIMEOUT_USEC);
		}
	}
	else
	{
		SCIXLLogger::DebugLog(
			"ReceiveUDPData -> No valid RX sockets available. EI: %d.",
			einum);
	}

	// Preserve existing EI link-status handling.
	if (einum == 0)
	{
		if (anyData)
		{
			bool wasFail =
				static_cast<SCIXLApp*>(AfxGetApp())->_bEI1LinkFail;

			isendrecvOk1 = true;

			static_cast<SCIXLApp*>(AfxGetApp())->_bEI1LinkFail = false;

			linkFailureCntEI1 = 0;

			if (wasFail || !_k5dLinkUpPosted[systemIndex])
			{
				EventManager::GetInstance()->PostMessage(
					Event::SYSTEM1_LINKUP);

				_k5dLinkUpPosted[systemIndex] = true;
			}

			EventManager::GetInstance()->PostMessage(
				Event::SEND_COMMOK1);
		}
		else if (timedOut || receivedInvalidPacket) // 28-12-2026 Fix to Keep the SCIXL Application in Cyan when Invalid data, Bad CRC, Wrong data and Garbage values are sent by any simulator through wire in UDP.
		{
			linkFailureCntEI1++;

			if (linkFailureCntEI1 > 5)
			{
				bool wasFail =
					static_cast<SCIXLApp*>(AfxGetApp())->_bEI1LinkFail;

				static_cast<SCIXLApp*>(AfxGetApp())->_bEI1LinkFail = true;

				isendrecvOk1 = false;

				_k5dLinkUpPosted[systemIndex] = false;

				if (!wasFail)
				{
					EventManager::GetInstance()->PostMessage(
						Event::SYSTEM1_FAILURE);
				}
			}
		}
	}
	else
	{
		if (anyData)
		{
			bool wasFail =
				static_cast<SCIXLApp*>(AfxGetApp())->_bEI2LinkFail;

			isendrecvOk1 = true;

			static_cast<SCIXLApp*>(AfxGetApp())->_bEI2LinkFail = false;

			linkFailureCntEI2 = 0;

			if (wasFail || !_k5dLinkUpPosted[systemIndex])
			{
				EventManager::GetInstance()->PostMessage(
					Event::SYSTEM2_LINKUP);

				_k5dLinkUpPosted[systemIndex] = true;
			}

			EventManager::GetInstance()->PostMessage(
				Event::SEND_COMMOK2);
		}
		else if (timedOut || receivedInvalidPacket) // 28-12-2026 Fix to Keep the SCIXL Application in Cyan when Invalid data, Bad CRC, Wrong data and Garbage values are sent by any simulator through wire in UDP.
		{
			linkFailureCntEI2++;

			if (linkFailureCntEI2 > 5)
			{
				bool wasFail =
					static_cast<SCIXLApp*>(AfxGetApp())->_bEI2LinkFail;

				static_cast<SCIXLApp*>(AfxGetApp())->_bEI2LinkFail = true;

				isendrecvOk1 = false;

				_k5dLinkUpPosted[systemIndex] = false;

				if (!wasFail)
				{
					EventManager::GetInstance()->PostMessage(
						Event::SYSTEM2_FAILURE);
				}
			}
		}
	}

	if (indicationDecoded)
	{
		SCIXLLogger::DebugLog(
			"ReceiveUDPData -> Publishing indication. EI: %d.",
			einum);

		// 17-12-2026 Code Review: Remove/comment for disabling HandleWatch diagnostics as this
		// should not go in Release build. Counts multiport publish rate vs AppLog rotation.
		SCIXLLogger::NoteHandleWatch(SCIXLLogger::HW_IND_PUBLISH);
		PublishIndication();
	}

	SCIXLLogger::DebugLog(
		"ReceiveUDPData -> Completed. EI: %d Return: %d AnyData: %d "
		"IndicationDecoded: %d TimedOut: %d InvalidPacket: %d.",
		einum,
		ret,
		anyData ? 1 : 0,
		indicationDecoded ? 1 : 0,
		timedOut ? 1 : 0,
		receivedInvalidPacket ? 1 : 0);

	return ret;
}


/****************************************************************************************
Method Name: SendUDPData
Description: This method Sends UDP Data
Arguments : int, int
Returns: int
*****************************************************************************************/
int UDPCommThread::SendUDPData(int einum, int destportnum)
{
    const int MAX_CONTROL_DATA = 1280;
    int dataLength = ConfigurationItem::GetInstance()->GetControlSize();

    if (dataLength <= 0 || dataLength > MAX_CONTROL_DATA)
    {
        SCIXLLogger::ErrorLog(
            "[TX] Invalid control data length. EI=%d Length=%d Max=%d.",
            einum, dataLength, MAX_CONTROL_DATA);
        LogK5DError(einum, 1, K5D_ERR_SEND, "control size");
        return false;
    }

    string vduname = ConfigurationItem::GetInstance()->GetVDUName();
    BYTE vduIdentifier = 0;

    if (vduname.compare("A") == 0)
        vduIdentifier = 0x60;
    else if (vduname.compare("B") == 0)
        vduIdentifier = 0x61;
    else if (vduname.compare("C") == 0)
        vduIdentifier = 0x62;
    else if (vduname.compare("D") == 0)
        vduIdentifier = 0x63;
	else if (vduname.compare("E") == 0) // 29-10-2026
		vduIdentifier = 0x64;
    else
    {
        SCIXLLogger::ErrorLog(
            "[TX] Invalid VDU name. EI=%d VDU=%s.",
            einum, vduname.c_str());
        LogK5DError(einum, 1, K5D_ERR_SEND, "invalid VDU name");
        return false;
    }

    // Packet: 12-byte header + configured control payload + 2-byte CRC.
    BYTE bytearr[MAX_CONTROL_DATA + 14] = { 0 };
    int length = 0;

    bytearr[length++] = (einum == 0) ? 0x01 : 0x11;
    bytearr[length++] = vduIdentifier;

    _sequencenum++;

    bytearr[length++] = (BYTE)(dataLength & 0xFF);
    bytearr[length++] = (BYTE)((dataLength >> 8) & 0xFF);

    bytearr[length++] = (BYTE)((_sequencenum >> 0) & 0xFF);
    bytearr[length++] = (BYTE)((_sequencenum >> 8) & 0xFF);
    bytearr[length++] = (BYTE)((_sequencenum >> 16) & 0xFF);
    bytearr[length++] = (BYTE)((_sequencenum >> 24) & 0xFF);

    // Reserved header bytes.
    bytearr[length++] = 0x00;
    bytearr[length++] = 0x00;
    bytearr[length++] = 0x00;
    bytearr[length++] = 0x00;

    // Copy the command payload exactly once. Detailed per-byte transmit
    // dumps are intentionally omitted to prevent rapid log-file growth.
    memcpy(bytearr + length, _sendcommandlist, dataLength);
    length += dataLength;

    USHORT crcval = (USHORT)GetCRC((char*)bytearr, dataLength + 12);
    bytearr[length++] = (BYTE)((crcval >> 8) & 0xFF);
    bytearr[length++] = (BYTE)(crcval & 0xFF);

    int vv = SOCKET_ERROR;
    int socketError = 0;

    if (einum == 0)
    {
        if (server_socket_send != INVALID_SOCKET)
        {
            vv = sendto(
                server_socket_send,
                (const char*)bytearr,
                length,
                0,
                (SOCKADDR*)&remoteserver_1,
                sizeof(remoteserver_1));

			if (vv == SOCKET_ERROR)
			{
				const int socketError = WSAGetLastError();

				SCIXLLogger::ErrorLog(
					"[TX] sendto failed. EI=%d Socket=%lu "
					"PacketBytes=%d WSAError=%d.",
					einum,
					static_cast<unsigned long>(server_socket_send), /* 11-12-2026 Code Review: long long is not C++98; SOCKET is 32-bit on Win32 */
					length,
					socketError);

				LogK5DError(
					einum, 1, K5D_ERR_SEND, "sendto");

				return false;
			}
        }
        else
        {
            socketError = WSAENOTSOCK;
        }
    }
    else
    {
        if (sys2_server_socket_send != INVALID_SOCKET)
        {
            vv = sendto(
                sys2_server_socket_send,
                (const char*)bytearr,
                length,
                0,
                (SOCKADDR*)&sys2_remoteserver_1,
                sizeof(sys2_remoteserver_1));

			if (vv == SOCKET_ERROR)
			{
				const int socketError = WSAGetLastError();

				SCIXLLogger::ErrorLog(
					"[TX] sendto failed. EI=%d Socket=%lu "
					"PacketBytes=%d WSAError=%d.",
					einum,
					static_cast<unsigned long>(sys2_server_socket_send), /* 11-12-2026 Code Review: long long is not C++98; SOCKET is 32-bit on Win32 */
					length,
					socketError);

				LogK5DError(
					einum, 1, K5D_ERR_SEND, "sendto");

				return false;
			}
        }
        else
        {
            socketError = WSAENOTSOCK;
        }
    }

    if (vv != SOCKET_ERROR)
    {
        // One compact line per successful send; no payload dump.
        // 11-12-2026 Code Review: InfoLog -> DebugLog (one line per send cycle).
        SCIXLLogger::DebugLog(
            "[TX] EI=%d VDU=%s Seq=%u PayloadBytes=%d PacketBytes=%d "
            "First=0x%02X Last=0x%02X Sent=%d.",
            einum,
            vduname.c_str(),
            _sequencenum,
            dataLength,
            length,
            (unsigned char)_sendcommandlist[0],
            (unsigned char)_sendcommandlist[dataLength - 1],
            vv);

        ClearK5DError(einum, 1, K5D_ERR_SEND);
        return true;
    }

    if (socketError == 0)
        socketError = WSAGetLastError();

    SCIXLLogger::ErrorLog(
        "[TX] UDP send failed. EI=%d VDU=%s Seq=%u PayloadBytes=%d "
        "PacketBytes=%d Error=%d.",
        einum, vduname.c_str(), _sequencenum, dataLength, length, socketError);

    LogK5DError(einum, 1, K5D_ERR_SEND, "sendto");
    return false;
}

/****************************************************************************************
Method Name: CloseK5DSocket
Description: This method Closes K5D Socket.
Arguments : int
Returns: void
*****************************************************************************************/

void UDPCommThread::CloseK5DSocket(int einum)
{
	if (einum == 0)
	{
		CloseOneK5DSocket(server_socket_1);
		CloseOneK5DSocket(server_socket_2);
		CloseOneK5DSocket(server_socket_3);
		CloseOneK5DSocket(server_socket_4);
		CloseOneK5DSocket(server_socket_5);
		CloseOneK5DSocket(server_socket_6);
		CloseOneK5DSocket(server_socket_7);
		CloseOneK5DSocket(server_socket_8);
		CloseOneK5DSocket(server_socket_send);
	}
	else
	{
		CloseOneK5DSocket(sys2_server_socket_1);
		CloseOneK5DSocket(sys2_server_socket_2);
		CloseOneK5DSocket(sys2_server_socket_3);
		CloseOneK5DSocket(sys2_server_socket_4);
		CloseOneK5DSocket(sys2_server_socket_5);
		CloseOneK5DSocket(sys2_server_socket_6);
		CloseOneK5DSocket(sys2_server_socket_7);
		CloseOneK5DSocket(sys2_server_socket_8);
		CloseOneK5DSocket(sys2_server_socket_send);
	}
}
/****************************************************************************************
Method Name: IsCommOk
Description: This method Checks if communication is OK
Arguments : int, bool
Returns: void
*****************************************************************************************/

void UDPCommThread::IsCommOk(int einum, bool isSendRecvOk1)
{
	if (einum == 0)	// Code added by vasanth on 03-06-2024 - For Myanmar Startup Delay.
	{
		if ((isSendRecvOk1 == true))
		{
			EventManager::GetInstance()->PostMessage(Event::INTERLOCKING_LINK_OK);
			bSys1linkfail = false;
			static_cast<SCIXLApp*>(AfxGetApp())->_bEI1LinkFail = false;
		}
		else
		{
			TRACE("communication is completely out\n");
			linkStatus = false;
			bSys1linkfail = true;
			static_cast<SCIXLApp*>(AfxGetApp())->_bEI1LinkFail = true;
		}

	}
	else
	{
		if ((isSendRecvOk1 == true))
		{
			bSys2linkfail = false;
			EventManager::GetInstance()->PostMessage(Event::INTERLOCKING_LINK_OK);
			static_cast<SCIXLApp*>(AfxGetApp())->_bEI2LinkFail = false;
		}
		else
		{
			TRACE("communication is completely out\n");
			linkStatus = false;
			bSys2linkfail = true;
			static_cast<SCIXLApp*>(AfxGetApp())->_bEI2LinkFail = true;
		}

	}

	if ((static_cast<SCIXLApp*>(AfxGetApp())->_bEI1LinkFail == true) && (static_cast<SCIXLApp*>(AfxGetApp())->_bEI2LinkFail == true))
	{
		EventManager::GetInstance()->PostMessage(Event::INTERLOCKING_LINK_FAILURE);
	}
}

/****************************************************************************************
Method Name: GetCRC
Description: This method will Get the CRC
Arguments : char*,int
Returns: int
*****************************************************************************************/
int UDPCommThread::GetCRC(char* buffer, int buflen)
{
	USHORT	acc;														/* CRC‰‰ŽZŒ‹‰Ê—pÜ°¸´Ø±					*/
	char	a, h, l;													/* CRC‰‰ŽZ—pÜ°¸´Ø±						*/
																		/*										*/
	acc = 0;															/*										*/
	while (buflen--)															/* ÊÞ¯Ì§’·•ªÙ°Ìß						*//*10/11/18*/
	{																	/*										*/
		a = (char)(((acc) >> 8) ^ (*buffer++));							/*										*/
		h = CRCTblUDP1[(a & 0x00ff)];									/*										*/
		l = (char)((acc) & 0x00ff);									/*										*/
		h = h ^ l;														/*										*/
		l = CRCTblUDP2[(a & 0x00ff)];									/*										*/
		acc = ((short)h << 8) | ((short)l & 0x00ff);					/*										*/
	}																	/*										*/
	return(acc);
}

/****************************************************************************************
Method Name: StopCommunication
Description: This method will Stop communication
Arguments : void
Returns: void
*****************************************************************************************/
void UDPCommThread::StopCommunication()
{
    // Request the Run() loop to exit. Run() owns normal socket use and closes
    // its EI socket group when its loop ends. The caller must ensure the
    // CWinThread has fully exited before destroying this object.
    isCommLoopRunning = false;
    isComEstablished = false;
}

/****************************************************************************************
Method Name: Decodedata
Description: This method Decodes received data
Arguments : int, const char*,int
Returns: void
*****************************************************************************************/
void UDPCommThread::Decodedata(
	int destportnum,
	const char* data,
	int datasize)
{
	if (data == NULL || datasize <= 0)
	{
		SCIXLLogger::ErrorLog(
			"K5D indication data invalid. Port=%d, Size=%d.",
			destportnum,
			datasize);
		return;
	}

	if (destportnum < 1 || destportnum > 8)
	{
		SCIXLLogger::ErrorLog(
			"K5D indication port %d is outside 1-8.",
			destportnum);
		return;
	}

	const INT portBytes = K5D_INDICATION_PORT_BYTES;
	const INT payloadStart = 12;
	const INT crcBytes = 2;
	//const INT crcBytes = 2 + 1; // 29-10-2026
	const INT payloadBytes = portBytes - payloadStart - crcBytes;

	if (portBytes <= 0 || payloadBytes <= 0)
	{
		SCIXLLogger::ErrorLog(
			"K5D indication port configuration is invalid.");
		return;
	}

	const bool range1Valid =
		indicationstaddr >= 0 &&
		indicationstaddr <= indicationendaddr;

	const bool range2Valid =
		indicationstaddr1 > 0 &&
		indicationstaddr1 <= indicationendaddr1;

	if ((!range1Valid && !range2Valid) ||
		!IndicationUsesPort(destportnum))
	{
		SCIXLLogger::ErrorLog(
			"K5D indication range does not match port %d. "
			"Range1=%d-%d, Range2=%d-%d.",
			destportnum,
			indicationstaddr,
			indicationendaddr,
			indicationstaddr1,
			indicationendaddr1);
		return;
	}

	// Only decode bytes available in this UDP datagram.
	// The caller must pass the indication payload, not the complete
	// protocol packet, if the 12-byte header and 2-byte CRC are present.
	const INT portBase =
		(destportnum - 1) * portBytes;

	// ReceiveUDPData passes the complete UDP packet:
	// 12-byte header + payload + 2-byte CRC.
	if (datasize <= payloadStart + crcBytes)
	{
		SCIXLLogger::ErrorLog(
			"K5D indication packet contains no payload. "
			"Port=%d Size=%d.",
			destportnum,
			datasize);
		return;
	}

	const INT receivedPayloadBytes =
		datasize - payloadStart - crcBytes;

	INT copyLength =
		(receivedPayloadBytes < payloadBytes)
		? receivedPayloadBytes
		: payloadBytes;

	if (copyLength > payloadBytes)
	{
		copyLength = payloadBytes;
	}

	// 11-12-2026 Code Review: per-packet trace lines in this function are DebugLog.
	SCIXLLogger::DebugLog(
		"Payload Bytes=%d, Payload Start=%d",
		payloadBytes, payloadStart);

	bool bIsbOutofBound = false; // 29-10-2026
	bool bFirstDataOffsetRead = false; // 29-10-2026
	UINT nFirstDataOffsetRead = 0; // 29-10-2026

	INT offsetcnt = 0; // 29-10-2026
	for (offsetcnt = 0;
		offsetcnt < copyLength;
		++offsetcnt)
	{
		if (bIsbOutofBound == true) // 29-10-2026
			break;

		// Global address includes the reserved port header.
		const INT globalAddr =
			portBase + payloadStart + offsetcnt;

		const INT packetOffset = payloadStart + offsetcnt;

		const BYTE bytval =
			static_cast<BYTE>(
				static_cast<unsigned char>(data[packetOffset]));

		bool inRange1 = false;
		bool inRange2 = false;

		if (range1Valid &&
			globalAddr >= indicationstaddr &&
			globalAddr <= indicationendaddr)
		{
			inRange1 = true;
		}

		if (range2Valid &&
			globalAddr >= indicationstaddr1 &&
			globalAddr <= indicationendaddr1)
		{
			inRange2 = true;
		}

		if (!inRange1 && !inRange2)
		{
			continue;
		}

		INT offset_inio = 0;

		if (inRange1)
		{
			offset_inio =
				globalAddr - indicationstaddr;
		}
		else
		{
			// Map the second range immediately after the first.
			const INT firstRangeSize =
				indicationendaddr - indicationstaddr + 1;

			offset_inio =
				firstRangeSize +
				(globalAddr - indicationstaddr1);
		}

		if (offset_inio < 0 ||
			offset_inio >(INT_MAX / 8))
		{
			SCIXLLogger::ErrorLog(
				"K5D indication destination offset invalid. "
				"Port=%d, GlobalAddr=%d, Offset=%d.",
				destportnum,
				globalAddr,
				offset_inio);
			continue;
		}

		if (bFirstDataOffsetRead == false)
		{
			SCIXLLogger::DebugLog(
				"Data Start Location=%d",
				offsetcnt);

			nFirstDataOffsetRead = offsetcnt;
		}

		bFirstDataOffsetRead = true;

		const INT firstBitIndex = offset_inio * 8;

		for (INT bit = 0; bit < 8; ++bit)
		{
			const INT offset_data = firstBitIndex + bit;
			const bool state = ((bytval >> bit) & 0x01) != 0;

			const INT boardIndicationCount =
				(board != NULL)
				? board->GetIndicationBitLstSize()
				: 0;

			// 15-12-2026 Code Review: LOGS 1.zip showed Index=474 with BoardCount=472 every cycle.
			// The write used to happen before this check and could grow _indicationInfoLst without bound.
			if (offset_data < 0 ||
				offset_data > boardIndicationCount + 1) // 29-10-2026
			{
				// 17-12-2026 Code Review: [IND_RANGE] as [ERROR] via ErrorLogAlways (Level=ERROR or INFO).
				SCIXLLogger::NoteHandleWatch(SCIXLLogger::HW_IND_RANGE);
				SCIXLLogger::ErrorLogAlways(
					"[IND_RANGE] Stopping further processing as Invalid board indication index. "
					"Port=%d GlobalAddr=%d Index=%d BoardCount=%d.",
					destportnum,
					globalAddr,
					offset_data,
					boardIndicationCount);

				bIsbOutofBound = true;

				break;
			}

			_indicationInfoLst[offset_data] = state;

			// 11-12-2026 Code Review: was called for every bit of every packet (thousands of
			// lookups and log lines per second). Now only when DEBUG logging is enabled.
			if (SCIXLLogger::IsLevelEnabled(SCIXLLogger::DEBUGLOG))
			{
				DisplayIndicationBitName(offset_data); // 29-10-2026
			}



		}

#ifdef _TESTING_UDP_DATA_
		std::ostringstream oss;

		oss << "[K5D DECODE]"
			<< " Port=" << destportnum
			<< " PortBase=" << portBase
			<< " BufferOffset=" << offsetcnt
			<< " GlobalAddr=" << globalAddr
			<< " Range1=" << (inRange1 ? "YES" : "NO")
			<< " Range2=" << (inRange2 ? "YES" : "NO")
			<< " IndicationOffset=" << offset_inio
			<< " RawByte=0x"
			<< std::hex
			<< static_cast<int>(
				static_cast<unsigned char>(data[offsetcnt]));

		OutputDebugStringA(oss.str().c_str());
		OutputDebugStringA("\n");
#endif
	}
	
	SCIXLLogger::DebugLog(
			"Started at=%d Stopped at=%d Skipped Bytes=%d",
			nFirstDataOffsetRead, offsetcnt, copyLength - offsetcnt);

	SCIXLLogger::DebugLog(
		"Payload End=%d Data Read Size=%d",
		payloadStart + offsetcnt, offsetcnt);
}

/****************************************************************************************
Method Name: SetStationAddr
Description: This method Sets station address
Arguments : int
Returns: void
*****************************************************************************************/
void UDPCommThread::SetStationAddr(int stnAddr)
{
	cardNum = stnAddr;
}

/****************************************************************************************
Method Name: SetCommand
Description: This method sets the command.
Arguments: int stnAddr, int offset, int status
Returns: void
*****************************************************************************************/
void UDPCommThread::SetCommand(int stnAddr, int offset, int status)
{
	int bitoffset = 0;
	int bitoffpos = 0;
	int bitsize = 0;

	string vduname = ConfigurationItem::GetInstance()->GetVDUName();

	bitoffset = offset + STARTPOS;
	bitoffpos = bitoffset / ONEBYTE;
	bitsize = controlbitsize * ONEBYTE;

	if (bitoffset != 9)
	{
		SCIXLLogger::DebugLog(
			"Set Command -> bitoffset: %d bitoffpos: %d bitsize: %d.",
			bitoffset, bitoffpos, bitsize);
	}

	BYTE byte_value = 0;

	for (int bit = 0; bit < bitsize; bit++)
	{
		if (bit == bitoffset)
		{
			_commandlist[bitoffset] = (char)(status & 0xFF);

			// Update SYS1_OK status.
			if (!static_cast<SCIXLApp*>(AfxGetApp())->_bEI1LinkFail)
			{
				_commandlist[9] = 1;
			}
			else
			{
				_commandlist[9] = 0;
			}

			// Update SYS2_OK status.
			if (!static_cast<SCIXLApp*>(AfxGetApp())->_bEI2LinkFail)
			{
				_commandlist[10] = 1;
			}
			else
			{
				_commandlist[10] = 0;
			}

			// Calculate the byte position containing the command bit.
			int cmdval = bitoffset / ONEBYTE;

			FormatCommandData(&byte_value, cmdval);

			// Copy the formatted command byte.
			memcpy(&_vducommand, &byte_value, sizeof(BYTE));

			if (bitoffset != 9)
			{
				SCIXLLogger::DebugLog(
					"Set Command -> cmdval: %d _vducommand: 0x%02x "
					"_commandlist[bitoffset]: 0x%02x.",
					cmdval,
					static_cast<int>(_vducommand),
					static_cast<int>(_commandlist[bitoffset]));
			}

			// 11-12-2026 Code Review: bit name lookup/log only when DEBUG logging is enabled.
			if (SCIXLLogger::IsLevelEnabled(SCIXLLogger::DEBUGLOG))
			{
				DisplayBitName(offset);
			}

			break;
		}
	}

	_sendcommandlist[0] = 0x01;
	_sendcommandlist[bitoffpos] = _vducommand;
}


/****************************************************************************************
Method Name: FormatCommandData
Description: This method formats command data.
Arguments: BYTE * const, INT
Returns: void
*****************************************************************************************/
void UDPCommThread::FormatCommandData(BYTE* const pCtrlBuf, INT offset)
{
	BYTE byteValue = 0;
	BYTE mask = 1;

	SCIXLLogger::DebugLog(
		"FormatCommandData -> offset: %d pCtrlBuf: %p.",
		offset, (void*)pCtrlBuf);

	for (INT index = 0; index < 8; index++)
	{
		INT commandIndex = (offset * 8) + index;

		if (_commandlist[commandIndex] != 0)
		{
			byteValue = static_cast<BYTE>(byteValue | mask);

			SCIXLLogger::DebugLog(
				"FormatCommandData -> offset: %d commandIndex: %d "
				"index: %d mask: 0x%02X accumulatedByteValue: 0x%02X.",
				offset,
				commandIndex,
				index,
				mask,
				byteValue);
		}

		mask = static_cast<BYTE>(mask << 1);
	}

	if (pCtrlBuf != NULL)
	{
		*pCtrlBuf = byteValue;

		SCIXLLogger::DebugLog(
			"FormatCommandData -> offset: %d formattedByte: 0x%02X.",
			offset,
			byteValue);
	}
	else
	{
		SCIXLLogger::DebugLog(
			"FormatCommandData -> NULL output buffer. offset: %d.",
			offset);
	}
}
/****************************************************************************************
Method Name: ConvertStringToIntValue
Description: This method will Convert string to int
Arguments : std::string
Returns: Int
*****************************************************************************************/
INT UDPCommThread::ConvertStringToIntValue(std::string wordItem) const
{
	INT temp_unsig_int_value = 0;

	std::istringstream buffer(wordItem);

	buffer >> std::hex >> temp_unsig_int_value;

	return temp_unsig_int_value;
}
void UDPCommThread::OnTimer(const UINT_PTR nIDEvent)
{
	switch (nIDEvent)
	{
	case ID_SEND_TIMER:
		int i = 0;
		KillTimer(AfxGetApp()->GetMainWnd()->GetSafeHwnd(), ID_SEND_TIMER);
		break;
	}
}

/****************************************************************************************
Method Name: IsAcceptableIndicationPacket
Description: 28-12-2026
             Fix to Keep the SCIXL Application in Cyan when Invalid data, Bad CRC, Wrong data and Garbage values are sent by any simulator through wire in UDP.
             Accept a received UDP datagram only when it is a complete indication packet.
             Packets longer than 2 bytes are rejected when they are shorter than the
             12-byte header plus 2-byte CRC, when DataLength does not match the received
             size, or when ValidateCRC() fails.
Arguments : const char*, int
Returns: bool
*****************************************************************************************/
bool UDPCommThread::IsAcceptableIndicationPacket(const char* buffer, int buflen)
{
	const int kHeaderBytes = 12;
	const int kCrcBytes = 2;
	const int kMinPacketBytes = kHeaderBytes + kCrcBytes;

	if (buffer == NULL || buflen < kMinPacketBytes)
		return false;

	const unsigned char* packet = reinterpret_cast<const unsigned char*>(buffer);
	const unsigned int dataLenBe =
		(static_cast<unsigned int>(packet[0]) << 8) | static_cast<unsigned int>(packet[1]);
	const unsigned int dataLenLe =
		(static_cast<unsigned int>(packet[1]) << 8) | static_cast<unsigned int>(packet[0]);

	if (dataLenBe == 0 && dataLenLe == 0)
		return false;

	const bool lengthMatches =
		(buflen == static_cast<int>(kHeaderBytes + dataLenBe + kCrcBytes)) ||
		(buflen == static_cast<int>(dataLenBe)) ||
		(buflen == static_cast<int>(kHeaderBytes + dataLenLe + kCrcBytes)) ||
		(buflen == static_cast<int>(dataLenLe));

	if (!lengthMatches)
		return false;

	if (!ValidateCRC(const_cast<char*>(buffer), buflen))
		return false;

	return true;
}

/****************************************************************************************
Method Name: ValidateCRC
Description: This method will validate the CRC of received data.
Arguments : char*,int
Returns: bool
*****************************************************************************************/
bool UDPCommThread::ValidateCRC(char* buffer, int buflen)
{
	// 28-12-2026
	// Fix to Keep the SCIXL Application in Cyan when Invalid data, Bad CRC, Wrong data and Garbage values are sent by any simulator through wire in UDP.
	if (buffer == NULL || buflen < 2)
		return false;

	INT totalbytes = buflen - 2;
	USHORT crcval = GetCRC(buffer, totalbytes);
	BYTE val1 = buffer[buflen - 2];
	BYTE val2 = buffer[buflen - 1];
	USHORT RcvCrcVal = (val1 << 8) + val2;

	if (RcvCrcVal == crcval)
		return true; //CRC matched 
	else
		return false;//CRC does not match
}
// K5D-MULTIPORT:
void UDPCommThread::ResetK5DSockets()
{
	server_socket_1 = INVALID_SOCKET;
	server_socket_2 = INVALID_SOCKET;
	server_socket_3 = INVALID_SOCKET;
	server_socket_4 = INVALID_SOCKET;
	server_socket_5 = INVALID_SOCKET;
	server_socket_6 = INVALID_SOCKET;
	server_socket_7 = INVALID_SOCKET;
	server_socket_8 = INVALID_SOCKET;
	server_socket_send = INVALID_SOCKET;
	sys2_server_socket_1 = INVALID_SOCKET;
	sys2_server_socket_2 = INVALID_SOCKET;
	sys2_server_socket_3 = INVALID_SOCKET;
	sys2_server_socket_4 = INVALID_SOCKET;
	sys2_server_socket_5 = INVALID_SOCKET;
	sys2_server_socket_6 = INVALID_SOCKET;
	sys2_server_socket_7 = INVALID_SOCKET;
	sys2_server_socket_8 = INVALID_SOCKET;
	sys2_server_socket_send = INVALID_SOCKET;
	memset(&server_1, 0, sizeof(server_1));
	memset(&server_2, 0, sizeof(server_2));
	memset(&server_3, 0, sizeof(server_3));
	memset(&server_4, 0, sizeof(server_4));
	memset(&server_5, 0, sizeof(server_5));
	memset(&server_6, 0, sizeof(server_6));
	memset(&server_7, 0, sizeof(server_7));
	memset(&server_8, 0, sizeof(server_8));
	memset(&server_send, 0, sizeof(server_send));
	memset(&remoteserver_1, 0, sizeof(remoteserver_1));
	memset(&sys2_server_1, 0, sizeof(sys2_server_1));
	memset(&sys2_server_2, 0, sizeof(sys2_server_2));
	memset(&sys2_server_3, 0, sizeof(sys2_server_3));
	memset(&sys2_server_4, 0, sizeof(sys2_server_4));
	memset(&sys2_server_5, 0, sizeof(sys2_server_5));
	memset(&sys2_server_6, 0, sizeof(sys2_server_6));
	memset(&sys2_server_7, 0, sizeof(sys2_server_7));
	memset(&sys2_server_8, 0, sizeof(sys2_server_8));
	memset(&sys2_server_send, 0, sizeof(sys2_server_send));
	memset(&sys2_remoteserver_1, 0, sizeof(sys2_remoteserver_1));
	memset(_rxMessage, 0, sizeof(_rxMessage));
	memset(_k5dErrCount, 0, sizeof(_k5dErrCount));
	_k5dLinkUpPosted[0] = false;
	_k5dLinkUpPosted[1] = false;
}

int UDPCommThread::GetConfiguredRxPort(int einum, int portIndex)
{
	ConfigurationItem* cfg = ConfigurationItem::GetInstance();
	if (einum == 0)
	{
		switch (portIndex)
		{
		case 1: return cfg->GetRxPrimaryPortNumber1();
		case 2: return cfg->GetRxPrimaryPortNumber2();
		case 3: return cfg->GetRxPrimaryPortNumber3();
		case 4: return cfg->GetRxPrimaryPortNumber4();
		case 5: return cfg->GetRxPrimaryPortNumber5();
		case 6: return cfg->GetRxPrimaryPortNumber6();
		case 7: return cfg->GetRxPrimaryPortNumber7();
		case 8: return cfg->GetRxPrimaryPortNumber8();
		default: return 0;
		}
	}
	switch (portIndex)
	{
	case 1: return cfg->GetRxSecondaryPortNumber1();
	case 2: return cfg->GetRxSecondaryPortNumber2();
	case 3: return cfg->GetRxSecondaryPortNumber3();
	case 4: return cfg->GetRxSecondaryPortNumber4();
	case 5: return cfg->GetRxSecondaryPortNumber5();
	case 6: return cfg->GetRxSecondaryPortNumber6();
	case 7: return cfg->GetRxSecondaryPortNumber7();
	case 8: return cfg->GetRxSecondaryPortNumber8();
	default: return 0;
	}
}

void UDPCommThread::CloseOneK5DSocket(SOCKET& sock)
{
	if (sock != INVALID_SOCKET)
	{
		closesocket(sock);
		// 17-12-2026 Code Review: Remove/comment for disabling HandleWatch diagnostics as this
		// should not go in Release build.
		SCIXLLogger::NoteHandleWatch(SCIXLLogger::HW_SOCKET_CLOSE);
		sock = INVALID_SOCKET;
	}
}

bool UDPCommThread::InitializeUDPReceiveSocket(SOCKET& sock, sockaddr_in& addr, int portnum, int einum, int portIndex)
{
	if (portnum == 0)
	{
		CloseOneK5DSocket(sock);
		memset(&addr, 0, sizeof(addr));
		return true;
	}
	CloseOneK5DSocket(sock);
	sock = socket(AF_INET, SOCK_DGRAM, 0);
	if (sock == INVALID_SOCKET)
	{
		LogK5DError(einum, portIndex, K5D_ERR_SOCKET, "socket");
		return false;
	}
	// 17-12-2026 Code Review: Remove/comment for disabling HandleWatch diagnostics as this
	// should not go in Release build.
	SCIXLLogger::NoteHandleWatch(SCIXLLogger::HW_SOCKET_OPEN);
	ClearK5DError(einum, portIndex, K5D_ERR_SOCKET);
	// Disable WSAECONNRESET notifications for UDP sockets where supported.
	// Failure is logged but does not prevent binding the receive socket.
	{
		BOOL bNewBehavior = FALSE;
		DWORD dwBytesReturned = 0;
		if (WSAIoctl(sock, SIO_UDP_CONNRESET, &bNewBehavior,
			sizeof(bNewBehavior), NULL, 0, &dwBytesReturned, NULL, NULL) == SOCKET_ERROR)
		{
			LogK5DError(einum, portIndex, K5D_ERR_IOCTL, "WSAIoctl");
		}
		else
		{
			ClearK5DError(einum, portIndex, K5D_ERR_IOCTL);
		}
	}
	memset(&addr, 0, sizeof(addr));
	addr.sin_family = AF_INET;
	addr.sin_addr.s_addr = INADDR_ANY;
	addr.sin_port = htons(static_cast<u_short>(portnum));
	if (bind(sock, (sockaddr*)&addr, sizeof(addr)) == SOCKET_ERROR)
	{
		LogK5DError(einum, portIndex, K5D_ERR_BIND, "bind");
		CloseOneK5DSocket(sock);
		return false;
	}
	ClearK5DError(einum, portIndex, K5D_ERR_BIND);
	return true;
}

void UDPCommThread::LogK5DError(int einum, int portnum, int errType, const char* text)
{
	int systemIndex = (einum == 0) ? 0 : 1;
	int portIndex = portnum - 1;
	if (portIndex < 0 || portIndex > 7 || errType < 0 || errType > 7)
	{
		return;
	}
	int& count = _k5dErrCount[systemIndex][portIndex][errType];
	if (count < 3)
	{
		SCIXLLogger::ErrorLog("K5D system %d port %d %s failed. WSA %d", einum + 1, portnum, text, WSAGetLastError());
	}
	if (count < 1000000)
	{
		count++;
	}
}

void UDPCommThread::ClearK5DError(int einum, int portnum, int errType)
{
	int systemIndex = (einum == 0) ? 0 : 1;
	int portIndex = portnum - 1;
	if (portIndex < 0 || portIndex > 7 || errType < 0 || errType > 7)
	{
		return;
	}
	int& count = _k5dErrCount[systemIndex][portIndex][errType];
	if (count > 3)
	{
		SCIXLLogger::InfoLog("K5D system %d port %d recovered after %d suppressed errors.", einum + 1, portnum, count - 3);
	}
	count = 0;
}

/****************************************************************************************
Method Name: ReportCycleFailure
Description: 11-12-2026 Code Review: called by Run() when a communication cycle ended with an
			 exception. Applies the same link failure counting as a receive timeout in
			 ReceiveUDPData(), so more than 5 failed cycles in a row post SYSTEMx_FAILURE.
Arguments : einum - EI number (0 or 1), isendrecvOk1 - link status flag of Run()
Returns: void
*****************************************************************************************/
void UDPCommThread::ReportCycleFailure(int einum, bool &isendrecvOk1)
{
	int systemIndex = (einum == 0) ? 0 : 1;
	int& failCount = (einum == 0) ? linkFailureCntEI1 : linkFailureCntEI2;
	failCount++;
	if (failCount > 5)
	{
		SCIXLApp* app = static_cast<SCIXLApp*>(AfxGetApp());
		bool& linkFail = (einum == 0) ? app->_bEI1LinkFail : app->_bEI2LinkFail;
		bool wasFail = linkFail;
		linkFail = true;
		isendrecvOk1 = false;
		_k5dLinkUpPosted[systemIndex] = false;
		if (!wasFail)
		{
			SCIXLLogger::ErrorLog("UDPCommThread: EI %d link declared failed after repeated cycle exceptions.", einum + 1);
			EventManager::GetInstance()->PostMessage((einum == 0) ? Event::SYSTEM1_FAILURE : Event::SYSTEM2_FAILURE);
		}
	}
}
//

//

void UDPCommThread::PublishIndication()
{
	// Publish every decoded map, including a map in which all bits are false.
	if (board != NULL && !_indicationInfoLst.empty())
	{
		board->UpdateInioIndicationMap(_indicationInfoLst);

		// Keep the existing time-correction behavior unchanged.
		INT IsTimeCorrectionEnabled =
			ConfigurationItem::GetInstance()->GetEnableTimeCorrection();
		if (IsTimeCorrectionEnabled == 1)
		{
			static bool flag = true;
			// 11-12-2026 Code Review: RAII guard so the lock is released even if an exception
			// is thrown below (was EnterCriticalSection/LeaveCriticalSection).
			CommThreadLockGuard lock_guard(csCommThread);

			IOBitList* indicationList = board->GetUpdatedIndicationList();

			// 11-12-2026 Code Review: logged every indication bit on every cycle when time
			// correction is enabled. Now only when DEBUG logging is enabled.
			if (indicationList != NULL && SCIXLLogger::IsLevelEnabled(SCIXLLogger::DEBUGLOG))
			{
				for (INT i = 0;
					i < board->GetIndicationBitLstSize();
					++i)
				{
					Bit* bit = indicationList->GetAt(i);

					if (bit != NULL)
					{
						SCIXLLogger::DebugLog(
							"[IND_BOARD_MAP] BoardIndex=%d Name=%s State=%d.",
							i,
							bit->GetBitName().c_str(),
							bit->GetState() ? 1 : 0);
					}
				}
			}

			IOBitList* rIndList = board->GetUpdatedIndicationList();
			for (int nIndex = 0; nIndex < board->GetIndicationBitLstSize(); nIndex++)
			{
				if (rIndList != NULL)
				{
					Bit* bit = rIndList->GetAt(nIndex);
					if (bit != NULL)
					{
						string bitName = bit->GetBitName();
						string timeCorrectionBit =
							ConfigurationItem::GetInstance()->GetTimeCorrectionIndicationFromEI();
						if (strcmp(bitName.c_str(), timeCorrectionBit.c_str()) == 0)
						{
							if (bit->GetState())
							{
								if (flag)
								{
									EventManager::GetInstance()->PostMessage(Event::TIMECORRECTION);
									flag = false;
								}
							}
							else
							{
								flag = true;
							}
						}
					}
				}
			}
		}
	}
	else if (board == NULL)
	{
		SCIXLLogger::ErrorLog("[K5D_PUBLISH] Communication board is NULL; indication map not published.");
	}

	_indicationInfoLst.clear();
	EventManager::GetInstance()->PostMessage(Event::INTERLOCKING_LINK_OK);
	EventManager::GetInstance()->PostMessage(Event::INDICATION_RCVD, cardNum);
	commCmd = SEND_DATA;
	TRACE("Indication message received for : %d\n", cardNum);
}

// 29-10-2026
void UDPCommThread::DisplayAllControlBitNames()
{
	// 11-12-2026 Code Review: full bit list dump only when DEBUG logging is enabled.
	if (!SCIXLLogger::IsLevelEnabled(SCIXLLogger::DEBUGLOG))
	{
		return;
	}

	std::string bitName = "";
	IOBitList* const ioList = NULL;

	const StationConfigMap* const stnConfigMap = ConfigurationItem::GetInstance()->GetStationConfiguration();
	for (StationConfigMap::const_iterator it = stnConfigMap->begin();
		it != stnConfigMap->end(); it++)
	{
		const INT stnAddress = it->second->GetStationAddress();
		CommunicationBoardManager* const comManagerObj = CommunicationBoardManager::GetInstance();
		CommunicationBoard* board(NULL);
		board = comManagerObj->GetCommunicationBoard(stnAddress);
		if (board == NULL || board->GetControlBitList() == NULL) // 11-12-2026 Code Review: NULL check
		{
			continue;
		}
		const IOBitList* const bitlist = board->GetControlBitList();

		for (UINT bitOffset = 0; bitOffset < board->GetControlBitLstSize(); bitOffset++)
		{
			if (bitlist->GetAt(bitOffset) == NULL) // 11-12-2026 Code Review: NULL check
			{
				break;
			}
			bitName = bitlist->GetAt(bitOffset)->GetBitName();
			if (bitName == "")
			{
				break;
			}
			SCIXLLogger::DebugLog("[Station BitName - Control]=%s at locatin %d.", bitName.c_str(), bitOffset);
		}
	}
}

void UDPCommThread::DisplayAllIndicationBitNames()
{
	// 11-12-2026 Code Review: full bit list dump only when DEBUG logging is enabled.
	if (!SCIXLLogger::IsLevelEnabled(SCIXLLogger::DEBUGLOG))
	{
		return;
	}

	std::string bitName = "";
	IOBitList* const ioList = NULL;

	const StationConfigMap* const stnConfigMap = ConfigurationItem::GetInstance()->GetStationConfiguration();
	for (StationConfigMap::const_iterator it = stnConfigMap->begin();
		it != stnConfigMap->end(); it++)
	{
		const INT stnAddress = it->second->GetStationAddress();
		CommunicationBoardManager* const comManagerObj = CommunicationBoardManager::GetInstance();
		CommunicationBoard* board(NULL);
		board = comManagerObj->GetCommunicationBoard(stnAddress);
		if (board == NULL || board->GetUpdatedIndicationList() == NULL) // 11-12-2026 Code Review: NULL check
		{
			continue;
		}
		const IOBitList* const bitlist = board->GetUpdatedIndicationList();

		for (UINT bitOffset = 0; bitOffset < board->GetIndicationBitLstSize(); bitOffset++)
		{
			if (bitlist->GetAt(bitOffset) == NULL) // 11-12-2026 Code Review: NULL check
			{
				break;
			}
			bitName = bitlist->GetAt(bitOffset)->GetBitName();
			if (bitName == "")
			{
				break;
			}
			SCIXLLogger::DebugLog("[Station BitName - Control]=%s at locatin %d.", bitName.c_str(), bitOffset);
		}
	}
}


void UDPCommThread::DisplayBitName(const int bitOffset)
{
	// 11-12-2026 Code Review: bitOffset - 1 is used as index, so 0 is invalid as well.
	if (bitOffset < 1 || !SCIXLLogger::IsLevelEnabled(SCIXLLogger::DEBUGLOG))
		return;

	std::string bitName = "";
	IOBitList* const ioList = NULL;

	const StationConfigMap* const stnConfigMap = ConfigurationItem::GetInstance()->GetStationConfiguration();
	for (StationConfigMap::const_iterator it = stnConfigMap->begin();
		it != stnConfigMap->end(); it++)
	{
		const INT stnAddress = it->second->GetStationAddress();
		CommunicationBoardManager* const comManagerObj = CommunicationBoardManager::GetInstance();
		CommunicationBoard* board(NULL);
		board = comManagerObj->GetCommunicationBoard(stnAddress);
		// 11-12-2026 Code Review: NULL and range checks before dereferencing.
		if (board == NULL || board->GetControlBitList() == NULL ||
			static_cast<UINT>(bitOffset - 1) >= static_cast<UINT>(board->GetControlBitLstSize()))
		{
			continue;
		}
		const IOBitList* const bitlist = board->GetControlBitList();
		if (bitlist->GetAt(bitOffset - 1) == NULL)
		{
			continue;
		}

		bitName = bitlist->GetAt(bitOffset - 1)->GetBitName();
		SCIXLLogger::DebugLog("[Station BitName - Control]=%s at location %d.", bitName.c_str(), bitOffset - 1);
		if (bitName != "")
		{
			break;
		}
	}
}

void UDPCommThread::DisplayIndicationBitName(const int bitOffset)
{
	if (bitOffset < 0 || !SCIXLLogger::IsLevelEnabled(SCIXLLogger::DEBUGLOG)) // 11-12-2026 Code Review
		return;

	std::string bitName = "";
	IOBitList* const ioList = NULL;

	const StationConfigMap* const stnConfigMap = ConfigurationItem::GetInstance()->GetStationConfiguration();
	for (StationConfigMap::const_iterator it = stnConfigMap->begin();
		it != stnConfigMap->end(); it++)
	{
		const INT stnAddress = it->second->GetStationAddress();
		CommunicationBoardManager* const comManagerObj = CommunicationBoardManager::GetInstance();
		CommunicationBoard* board(NULL);
		board = comManagerObj->GetCommunicationBoard(stnAddress);

		if (board == NULL) // 11-12-2026 Code Review: NULL check
			continue;

		if (bitOffset >= board->GetIndicationBitLstSize())
			break;

		const IOBitList* const bitlist = board->GetUpdatedIndicationList();
		if (bitlist == NULL || bitlist->GetAt(bitOffset) == NULL) // 11-12-2026 Code Review: NULL check
			continue;
		bitName = bitlist->GetAt(bitOffset)->GetBitName();
		SCIXLLogger::DebugLog("[Station BitName - Indication]=%s at location %d.", bitName.c_str(), bitOffset);
		if (bitName != "")
		{
			break;
		}
	}
}