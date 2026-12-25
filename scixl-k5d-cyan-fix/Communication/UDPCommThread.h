/*************************************************************************************
$File Name: UDPCommThread.h
$
Description:
This class is used to send and receive the data through UDP communication
$
Copyright© -2009 All Rights Reserved. TVM Signalling Transportation & Systems Pvt Ltd,
Bangalore.This computer program is the sole property of TVM Signalling Transportation
&  Systems Pvt Ltd, Bangalore. No part of the program may be copied or reproduced or
redistributed in any manner without written consent from the proprietor.
$
CVS Version ID: 1.1
$
Program Revision Information:
[03]	-	28-12-2026	-	Fix to Keep the SCIXL Application in Cyan when Invalid data, Bad CRC, Wrong data and Garbage values are sent by any simulator through wire in UDP.
[02]	-	Code Review		-	11-12-2026	-	Removed C++11 in-class array initializers (C++98 / VS2008 compatibility).
[01]	-	Mahendran J.	-	27-03-2026	-	Updated count of entries from bytes to bits. Fixed the issue where triggering signal SH37_SHN1.AVI resulted in simultaneous triggering of the following two bits: SH37_SHN1.AVI, SH22_16_21D.AVI
[00]	-	Sumita B  		-	02-01-23	-	Initial Design

***********************************************************************************/
#pragma once

#include "../include/precompiled.h"
#include "CommunicationBoardManager.h"
#include "../ApplicationEventLog/ApplicationEventLog.h"
// UDPCommThread

class UDPCommThread : public CWinThread
{
	DECLARE_DYNCREATE(UDPCommThread)

protected:
	UDPCommThread();// protected constructor used by dynamic creation
	virtual ~UDPCommThread();

public:
	UDPCommThread(int eiconnection);
	virtual BOOL InitInstance();
	virtual int ExitInstance();
	virtual int Run();
	int InitUDPConnection();
	void StopCommunication();
	// K5D-MULTIPORT:
	bool InitializeUDPReceiveSocket(SOCKET& sock, sockaddr_in& addr, int portnum, int einum, int portIndex);
	// 1401 This feature was commented by Gokulnath before 1401.
	void Decodedata(int nportnumber, const char* data, int datasize);
	void SetStationAddr(int stnAddr);
	void SetCommand(int stnAddr, int offset, int status);
	//void EI1CommLoop(); // Commented on 07-10-2026
	void OnTimer(const UINT_PTR nIDEvent);
	bool ValidateCRC(char * buffer, int buflen);
	// 28-12-2026 Fix to Keep the SCIXL Application in Cyan when Invalid data, Bad CRC, Wrong data and Garbage values are sent by any simulator through wire in UDP.
	bool IsAcceptableIndicationPacket(const char* buffer, int buflen);
	bool isCommLoopRunning;//Check communication loop
	bool isComEstablished;//Check if communication established
	INT controlbitsize; //Holds control bit size
	INT nControladdr; // Holds Control byte Starting Address // 07-10-2026
	// 1401 This feature was commented by Gokulnath before 1401.
	char message[1294]; // 11-12-2026 Code Review: C++11 in-class initializer removed (C++98); cleared by memset in the constructors
protected:
	int _ieinumber; //Holds EI number
	int GetCRC(char* buffer, int buflen);
	int _soureportnum;//Holds Source port number
	int _destportnum; //Holds destination port number 
	//int _sequencenum; //Holds sequence number	

	UINT _sequencenum; //Holds sequence number	

	bool bSys1linkfail;//Holds system1 link failure status
	bool bSys2linkfail; //Holds system2 link failure status
	int commCmd;//Holds communication command
	int ReceiveUDPData(int sourceportnum, int destportnum, bool &isendrecvOk1);
	void ReportCycleFailure(int einum, bool &isendrecvOk1); // 11-12-2026 Code Review: failed cycle counted as a receive timeout
	int SendUDPData(int sourceportnum, int destportnum);
	HANDLE	_comThreadHandle;//Thread Handle for EI communication.
	DWORD	_comThreadID;//Thread Handle's Id.
	sockaddr_in server_1;//Holds socket address for server1 for system 1
	SOCKET server_socket_1; //Holds server1 socket for system 1
	sockaddr_in server_2; //Holds socket address for server2 for system 1
	SOCKET server_socket_2; // Holds server2 socket for system 1
	sockaddr_in server_3;//Holds socket address for server3 for system 1
	SOCKET server_socket_3;//Holds server3 socket for system 1
	// K5D-MULTIPORT:
	sockaddr_in server_4;
	SOCKET server_socket_4;
	sockaddr_in server_5;
	SOCKET server_socket_5;
	sockaddr_in server_6;
	SOCKET server_socket_6;
	sockaddr_in server_7;
	SOCKET server_socket_7;
	sockaddr_in server_8;
	SOCKET server_socket_8;
	SOCKET server_socket_send; // Holds Sending server socket for system 1
	sockaddr_in remoteserver_1; // Holds socket address for Remote Server for system 1
	sockaddr_in server_send; // Holds socket address for sending server for system 1

	sockaddr_in sys2_server_1; // Holds socket address for server1 for system 2
	SOCKET sys2_server_socket_1;//Holds server1 socket for system 2
	sockaddr_in sys2_server_2;//Holds socket address for server2 for system 2
	SOCKET sys2_server_socket_2;// Holds server2 socket for system 2
	sockaddr_in sys2_server_3;//Holds socket address for server3 for system 2
	SOCKET sys2_server_socket_3;//Holds server3 socket for system 2
	// K5D-MULTIPORT:
	sockaddr_in sys2_server_4;
	SOCKET sys2_server_socket_4;
	sockaddr_in sys2_server_5;
	SOCKET sys2_server_socket_5;
	sockaddr_in sys2_server_6;
	SOCKET sys2_server_socket_6;
	sockaddr_in sys2_server_7;
	SOCKET sys2_server_socket_7;
	sockaddr_in sys2_server_8;
	SOCKET sys2_server_socket_8;
	SOCKET sys2_server_socket_send;// Holds Sending server socket for system 2
	sockaddr_in sys2_remoteserver_1;// Holds Remote Server for system 2
	sockaddr_in sys2_server_send;// Holds socket address for sending server for system 2
	bool bvalsendrecv1; //Holds Send receive value1
	bool bvalsendrecv2; //Holds Send receive value2
	map<INT, bool> _indicationInfoLst; //Holds indication Info list
	int cardNum; //Holds card number
	int linkFailureCntEI1;//Holds the count of link failed
	int linkFailureCntEI2;//Holds the count of link failed
	bool linkStatus;////Holds the status of communication link
	CommunicationBoardManager *_comManager;// Holds instance of CommunicationBoardManager class 
	void CloseK5DSocket(int einum);
	void IsCommOk(int einum, bool isSendRecvOk1);

	//char _commandlist[1024] = { 0 }; // Holds command list // 27-03-2026
	char _commandlist[8192]; // Holds command list // 27-03-2026 // 11-12-2026 Code Review: "= { 0 }" removed (C++11); cleared in the constructors
	char _sendcommandlist[1280]; // Holds send command list (MAX_CONTROL_DATA) // 11-12-2026 Code Review: "= { 0 }" removed (C++11); cleared in the constructors
	void FormatCommandData(BYTE * const pCtrlBuf, INT offset);
	//BYTE _vducommand;// Holds VDU command // 27-03-2026
	unsigned char _vducommand;// Holds VDU command

	INT indicationstaddr; // Holds indication address
	INT indicationendaddr; // Holds indication end address
	INT indicationstaddr1; // Holds indication address (second port)
	INT indicationendaddr1; // Holds indication end address (second port)

	//INT controlbitsize; //Holds control bit size
	CommunicationBoard *board; //Holds CommunicationBoard object
	CRITICAL_SECTION csCommThread; // Holds Critical section  for communication thread
    // Must be set to false initially and true only after
    // successful initialization of csCommThread.
    bool _csCommThreadInitialized;
	void SetUDPIPAddrandPortnum(int einum);
	INT ConvertStringToIntValue(std::string wordItem) const;


	// K5D-MULTIPORT:
	void ResetK5DSockets();
	int GetConfiguredRxPort(int einum, int portIndex);
    void CloseOneK5DSocket(SOCKET& sock);

    void LogK5DError(
        int einum,
        int portnum,
        int errType,
        const char* text);

    void ClearK5DError(
        int einum,
        int portnum,
        int errType);
	bool IndicationUsesPort(int portIndex) const;
	
	INT CalculateIndicationStartAddress(
		INT indicaaddr,
		INT indicationsize);

	INT indicaaddr;
	INT indicationsize;

	// Second indication range
	INT indicaaddr1;
	INT indicationsize1;

	void PublishIndication();
	char _rxMessage[8][1500];
    int _k5dErrCount[2][8][8];
    bool _k5dLinkUpPosted[2];

    // 27-10-2026
    bool IsRangeOnPort(
        INT rangeStart,
        INT rangeEnd,
        int portIndex) const;

    void DisplayAllIndicationBitNames(); // 29-10-2026
    void DisplayAllControlBitNames(); // 29-10-2026
    void DisplayBitName(const int bitOffset); // 29-10-2026
    void DisplayIndicationBitName(const int bitOffset); // 29-10-2026


    DECLARE_MESSAGE_MAP()
};


