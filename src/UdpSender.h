/**
 * @file UdpSender.h
 * @brief Winsock2 UDP *server* (SOCK_DGRAM + BIND) that sendto()s test packets to a client.
 */
#ifndef UDPPACKETSIM_UDPSENDER_H
#define UDPPACKETSIM_UDPSENDER_H

#include "PacketConfig.h"
#include "PacketBuilder.h"
#include <vector>
#include <string>

#ifdef _WIN32
#ifndef _WINSOCK2API_
#include <winsock2.h>
#endif
#ifndef _WINDOWS_
#include <windows.h>
#endif
#else
#ifndef HWND
typedef void* HWND;
#endif
#ifndef WM_APP
#define WM_APP 0x8000
#endif
#endif

#ifndef WM_APP_PACKET_SENT
#define WM_APP_PACKET_SENT   (WM_APP + 101)
#define WM_APP_SEND_ERROR    (WM_APP + 102)
#define WM_APP_THREAD_DONE   (WM_APP + 103)
#define WM_APP_CLIENT_LEARNED (WM_APP + 104)
#endif

/**
 * @struct SPacketSentInfo
 * @brief Heap-allocated payload posted to the UI thread (UI deletes it).
 */
struct SPacketSentInfo
{
    unsigned long sentCount;
    unsigned long serial;
    std::vector<BYTE> bytes;
    std::string error;
    std::string faultLabel;   /**< Valid / BadCRC / ... */
    std::string peerEndpoint; /**< "ip:port" of client sendto target */
    unsigned short bindPort;
};

/**
 * @class CUdpSender
 * @brief UDP server socket: BIND on LocalPort (61440..61447), sendto client.
 *
 * Role model:
 *  - Existing app = UDP client (SOCK_DGRAM, talks to a server that used BIND)
 *  - This simulator = UDP server (BIND), pushes valid or intentionally invalid
 *    payloads so you can verify client handling of bad data.
 */
class CUdpSender
{
public:
    CUdpSender();
    ~CUdpSender();

    /**
     * WSAStartup + socket(SOCK_DGRAM) + BIND(LocalPort).
     * DestIP/DestPort identify the client when ClientAddr_Configured.
     */
    int Open(const SNetworkConfig& net, std::string& errMsg);

    void Close();

    int SendOne(const SPacketConfig& cfg, CPacketBuilder& builder,
                unsigned long serial, HWND notifyWnd, std::string& errMsg);

    int Start(const SPacketConfig& cfg, HWND notifyWnd, std::string& errMsg);

    void Stop();

    bool IsRunning() const { return m_running != 0; }

    unsigned long SentCount() const { return m_sentCount; }
    unsigned long CurrentSerial() const { return m_serial; }
    void SetNextSerial(unsigned long serial) { m_serial = serial; }

    unsigned short BoundPort() const { return m_boundPort; }
    std::string PeerEndpoint() const;

private:
#ifdef _WIN32
    SOCKET m_sock;
    HANDLE m_stopEvent;
    HANDLE m_thread;
    CRITICAL_SECTION m_cs;
    bool m_csInit;
    sockaddr_in m_peer;
    bool m_havePeer;
#endif
    SPacketConfig m_cfg;
    CPacketBuilder m_builder;
    HWND m_notifyWnd;
    volatile long m_running;
    unsigned long m_sentCount;
    unsigned long m_serial;
    unsigned short m_boundPort;
    static long s_wsaUsers;

    int EnsureWsa(std::string& errMsg);
    void ReleaseWsa();

#ifdef _WIN32
    static unsigned __stdcall ThreadProc(void* arg);
    void ThreadMain();
    int EnsurePeer(std::string& errMsg);
    int SendBuffer(const std::vector<BYTE>& buf, std::string& errMsg);
    void PreparePacket(CPacketBuilder& builder, const SPacketConfig& cfg,
                       unsigned long serial, std::vector<BYTE>& packet,
                       std::string& faultLabel, std::string& errMsg);
    void PostSent(const std::vector<BYTE>& buf, unsigned long serial, const std::string& faultLabel);
    void PostError(const std::string& err);
#endif
};

#endif /* UDPPACKETSIM_UDPSENDER_H */
