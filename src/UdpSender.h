/**
 * @file UdpSender.h
 * @brief Winsock2 UDP sender with a worker thread (AfxBeginThread / _beginthreadex).
 */
#ifndef UDPPACKETSIM_UDPSENDER_H
#define UDPPACKETSIM_UDPSENDER_H

#include "PacketConfig.h"
#include "PacketBuilder.h"
#include <vector>
#include <string>

#ifdef _WIN32
/* When built with MFC PCH, winsock2 is already included after afxwin. */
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

/** Custom UI notifications (never touch UI from the worker). */
#ifndef WM_APP_PACKET_SENT
#define WM_APP_PACKET_SENT   (WM_APP + 101)
#define WM_APP_SEND_ERROR    (WM_APP + 102)
#define WM_APP_THREAD_DONE   (WM_APP + 103)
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
    std::string error; /**< empty on success path for WM_APP_PACKET_SENT */
    std::string payloadLabel; /**< Valid / BadCRC / ... */
    bool transmitted; /**< false when an invalid payload was built but not sent */

    SPacketSentInfo()
        : sentCount(0)
        , serial(0)
        , transmitted(true)
    {
    }
};

/**
 * @class CUdpSender
 * @brief Owns a datagram socket and an optional continuous-send worker thread.
 *
 * Stop() signals an event; the worker waits with WaitForSingleObject(interval)
 * so it terminates within one IntervalMs. Closing the owner dialog must call
 * Stop() and join before destroying this object.
 */
class CUdpSender
{
public:
    CUdpSender();
    ~CUdpSender();

    /**
     * Initialize Winsock (ref-counted) and open the UDP socket.
     * Validates DestIP with inet_addr (INADDR_NONE) and port 1..65535.
     */
    int Open(const SNetworkConfig& net, std::string& errMsg);

    void Close();

    /** Build and send a single packet; posts WM_APP_PACKET_SENT on success. */
    int SendOne(const SPacketConfig& cfg, CPacketBuilder& builder,
                unsigned long serial, HWND notifyWnd, std::string& errMsg);

    /**
     * Start continuous send on a worker thread.
     * @param notifyWnd receives WM_APP_* messages.
     */
    int Start(const SPacketConfig& cfg, HWND notifyWnd, std::string& errMsg);

    /** Signal stop and wait for the worker to exit. */
    void Stop();

    bool IsRunning() const { return m_running != 0; }

    unsigned long SentCount() const { return m_sentCount; }
    unsigned long CurrentSerial() const { return m_serial; }

    /** Set the next serial number used by the worker / SendOne path. */
    void SetNextSerial(unsigned long serial) { m_serial = serial; }

private:
#ifdef _WIN32
    SOCKET m_sock;
    HANDLE m_stopEvent;
    HANDLE m_thread;
    CRITICAL_SECTION m_cs;
    bool m_csInit;
#endif
    SPacketConfig m_cfg;
    CPacketBuilder m_builder;
    HWND m_notifyWnd;
    volatile long m_running;
    unsigned long m_sentCount;
    unsigned long m_attemptCount;
    unsigned long m_serial;
    static long s_wsaUsers;

    int EnsureWsa(std::string& errMsg);
    void ReleaseWsa();

#ifdef _WIN32
    static unsigned __stdcall ThreadProc(void* arg);
    void ThreadMain();
    int SendBuffer(const std::vector<BYTE>& buf, std::string& errMsg);
    void PostSent(const std::vector<BYTE>& buf, unsigned long serial,
                  const std::string& payloadLabel, bool transmitted);
    void PostError(const std::string& err);
    int PreparePacket(CPacketBuilder& builder, const SPacketConfig& cfg,
                      unsigned long serial, std::vector<BYTE>& packet,
                      std::string& payloadLabel, std::string& errMsg);
#endif
};

#endif /* UDPPACKETSIM_UDPSENDER_H */
