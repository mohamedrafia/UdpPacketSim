/**
 * @file UdpSender.cpp
 * @brief UDP send + worker thread.
 */
#include "UdpSender.h"
#include "Crc16.h"

#ifdef _WIN32

#include <process.h>
#include <ws2tcpip.h>
#include <cstdio>

#pragma comment(lib, "ws2_32.lib")

namespace
{
bool ValidateOutgoingCrc(const SPacketConfig& cfg, const std::vector<BYTE>& packet, std::string& errMsg)
{
    unsigned int crcStart = 0;
    unsigned int crcLen = 0;
    if (cfg.network.crcCoverage == CrcCoverage_DataOnly)
    {
        crcStart = cfg.appDataOffset;
        crcLen = cfg.appDataSize;
    }
    else
    {
        crcStart = 0;
        crcLen = cfg.crcOffset;
    }

    if (packet.empty()
        || !CCrc16::ValidatePacket(&packet[0], packet.size(), crcStart, crcLen, cfg.crcOffset,
                                   cfg.network.byteOrder == ByteOrder_Big))
    {
        errMsg = "CRC check failed before send (UDP GetCRC).";
        return false;
    }
    return true;
}
} /* anonymous */

long CUdpSender::s_wsaUsers = 0;

CUdpSender::CUdpSender()
    : m_sock(INVALID_SOCKET)
    , m_stopEvent(0)
    , m_thread(0)
    , m_csInit(false)
    , m_notifyWnd(0)
    , m_running(0)
    , m_sentCount(0)
    , m_attemptCount(0)
    , m_serial(0)
{
    InitializeCriticalSection(&m_cs);
    m_csInit = true;
    m_stopEvent = CreateEvent(0, TRUE, FALSE, 0); /* manual-reset */
}

CUdpSender::~CUdpSender()
{
    Stop();
    Close();
    if (m_stopEvent)
    {
        CloseHandle(m_stopEvent);
        m_stopEvent = 0;
    }
    if (m_csInit)
    {
        DeleteCriticalSection(&m_cs);
        m_csInit = false;
    }
}

int CUdpSender::EnsureWsa(std::string& errMsg)
{
    if (s_wsaUsers > 0)
    {
        ++s_wsaUsers;
        return 0;
    }
    WSADATA wsa;
    int r = WSAStartup(MAKEWORD(2, 2), &wsa);
    if (r != 0)
    {
        char buf[64];
        std::sprintf(buf, "WSAStartup failed (%d).", r);
        errMsg = buf;
        return 1;
    }
    s_wsaUsers = 1;
    return 0;
}

void CUdpSender::ReleaseWsa()
{
    if (s_wsaUsers <= 0)
        return;
    --s_wsaUsers;
    if (s_wsaUsers == 0)
        WSACleanup();
}

int CUdpSender::Open(const SNetworkConfig& net, std::string& errMsg)
{
    Close();
    if (EnsureWsa(errMsg) != 0)
        return 1;

    if (net.destPort < 1 || net.destPort > 65535)
    {
        errMsg = "DestPort must be in 1..65535.";
        ReleaseWsa();
        return 2;
    }

    unsigned long addr = inet_addr(net.destIp.c_str());
    if (addr == INADDR_NONE)
    {
        errMsg = "Invalid DestIP (inet_addr): " + net.destIp;
        ReleaseWsa();
        return 3;
    }

    m_sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (m_sock == INVALID_SOCKET)
    {
        char buf[64];
        std::sprintf(buf, "socket() failed (%d).", WSAGetLastError());
        errMsg = buf;
        ReleaseWsa();
        return 4;
    }

    if (net.localPort != 0)
    {
        sockaddr_in local;
        memset(&local, 0, sizeof(local));
        local.sin_family = AF_INET;
        local.sin_addr.s_addr = htonl(INADDR_ANY);
        local.sin_port = htons(net.localPort);
        if (bind(m_sock, reinterpret_cast<sockaddr*>(&local), sizeof(local)) != 0)
        {
            char buf[64];
            std::sprintf(buf, "bind(LocalPort=%u) failed (%d).",
                         static_cast<unsigned>(net.localPort), WSAGetLastError());
            errMsg = buf;
            closesocket(m_sock);
            m_sock = INVALID_SOCKET;
            ReleaseWsa();
            return 5;
        }
    }

    errMsg.clear();
    return 0;
}

void CUdpSender::Close()
{
    Stop();
    if (m_sock != INVALID_SOCKET)
    {
        closesocket(m_sock);
        m_sock = INVALID_SOCKET;
        ReleaseWsa();
    }
}

int CUdpSender::SendBuffer(const std::vector<BYTE>& buf, std::string& errMsg)
{
    if (m_sock == INVALID_SOCKET)
    {
        errMsg = "Socket is not open.";
        return 1;
    }

    sockaddr_in dest;
    memset(&dest, 0, sizeof(dest));
    dest.sin_family = AF_INET;
    dest.sin_port = htons(m_cfg.network.destPort);
    dest.sin_addr.s_addr = inet_addr(m_cfg.network.destIp.c_str());
    if (dest.sin_addr.s_addr == INADDR_NONE)
    {
        errMsg = "Invalid DestIP at send time.";
        return 2;
    }

    int n = sendto(m_sock,
                   reinterpret_cast<const char*>(buf.empty() ? 0 : &buf[0]),
                   static_cast<int>(buf.size()),
                   0,
                   reinterpret_cast<sockaddr*>(&dest),
                   sizeof(dest));
    if (n == SOCKET_ERROR)
    {
        char bufErr[80];
        std::sprintf(bufErr, "sendto failed, WSAGetLastError=%d", WSAGetLastError());
        errMsg = bufErr;
        return 3;
    }
    errMsg.clear();
    return 0;
}

void CUdpSender::PostSent(const std::vector<BYTE>& buf, unsigned long serial,
                          const std::string& payloadLabel, bool transmitted)
{
    if (!m_notifyWnd)
        return;
    SPacketSentInfo* info = new SPacketSentInfo();
    info->sentCount = m_sentCount;
    info->serial = serial;
    info->bytes = buf;
    info->payloadLabel = payloadLabel;
    info->transmitted = transmitted;
    ::PostMessage(m_notifyWnd, WM_APP_PACKET_SENT, 0, reinterpret_cast<LPARAM>(info));
}

int CUdpSender::PreparePacket(CPacketBuilder& builder, const SPacketConfig& cfg,
                              unsigned long serial, std::vector<BYTE>& packet,
                              std::string& payloadLabel, std::string& errMsg)
{
    payloadLabel = CPacketConfigLoader::PayloadFaultToString(cfg.network.payloadFault);
    if (builder.Build(cfg, serial, packet) != 0)
    {
        errMsg = builder.LastError();
        if (errMsg.empty())
            errMsg = "Packet build failed.";
        return 2;
    }

    if (cfg.network.payloadFault == PayloadFault_Valid)
    {
        if (!ValidateOutgoingCrc(cfg, packet, errMsg))
            return 4;
    }
    else
    {
        CPacketConfigLoader::ApplyPayloadFault(packet, cfg, cfg.network.payloadFault);
    }
    errMsg.clear();
    return 0;
}

void CUdpSender::PostError(const std::string& err)
{
    if (!m_notifyWnd)
        return;
    SPacketSentInfo* info = new SPacketSentInfo();
    info->sentCount = m_sentCount;
    info->serial = m_serial;
    info->error = err;
    ::PostMessage(m_notifyWnd, WM_APP_SEND_ERROR, 0, reinterpret_cast<LPARAM>(info));
}

int CUdpSender::SendOne(const SPacketConfig& cfg, CPacketBuilder& builder,
                        unsigned long serial, HWND notifyWnd, std::string& errMsg)
{
    m_cfg = cfg;
    m_notifyWnd = notifyWnd;

    if (m_sock == INVALID_SOCKET)
    {
        if (Open(cfg.network, errMsg) != 0)
            return 1;
    }

    std::vector<BYTE> packet;
    std::string payloadLabel;
    int prep = PreparePacket(builder, cfg, serial, packet, payloadLabel, errMsg);
    if (prep != 0)
        return prep;

    const bool transmit = CPacketConfigLoader::PayloadShouldTransmit(cfg.network.payloadFault);
    if (transmit)
    {
        if (SendBuffer(packet, errMsg) != 0)
            return 3;
        ++m_sentCount;
    }

    ++m_attemptCount;
    m_serial = serial;
    PostSent(packet, serial, payloadLabel, transmit);
    return 0;
}

int CUdpSender::Start(const SPacketConfig& cfg, HWND notifyWnd, std::string& errMsg)
{
    if (m_running)
    {
        errMsg = "Sender is already running.";
        return 1;
    }

    Stop(); /* clear previous thread handle if any */

    m_cfg = cfg;
    m_notifyWnd = notifyWnd;
    m_builder.SetConfig(cfg);

    if (m_sock == INVALID_SOCKET)
    {
        if (Open(cfg.network, errMsg) != 0)
            return 2;
    }

    ResetEvent(m_stopEvent);
    m_attemptCount = 0;
    m_running = 1;

    unsigned tid = 0;
    m_thread = reinterpret_cast<HANDLE>(_beginthreadex(0, 0, &CUdpSender::ThreadProc, this, 0, &tid));
    if (!m_thread)
    {
        m_running = 0;
        errMsg = "_beginthreadex failed.";
        return 3;
    }
    errMsg.clear();
    return 0;
}

void CUdpSender::Stop()
{
    if (m_stopEvent)
        SetEvent(m_stopEvent);

    if (m_thread)
    {
        /* Wait a bit longer than one interval */
        DWORD waitMs = m_cfg.network.intervalMs + 2000;
        if (waitMs < 3000)
            waitMs = 3000;
        WaitForSingleObject(m_thread, waitMs);
        CloseHandle(m_thread);
        m_thread = 0;
    }
    m_running = 0;
}

unsigned __stdcall CUdpSender::ThreadProc(void* arg)
{
    CUdpSender* self = reinterpret_cast<CUdpSender*>(arg);
    if (self)
        self->ThreadMain();
    return 0;
}

void CUdpSender::ThreadMain()
{
    const unsigned int interval = (m_cfg.network.intervalMs == 0) ? 1 : m_cfg.network.intervalMs;
    const unsigned int limit = m_cfg.network.packetCount; /* 0 = infinite */

    while (m_running)
    {
        /* Send first, then wait IntervalMs (or stop). Stop returns within one interval. */
        std::vector<BYTE> packet;
        unsigned long serial = m_serial;
        std::string err;
        std::string payloadLabel;
        if (PreparePacket(m_builder, m_cfg, serial, packet, payloadLabel, err) != 0)
        {
            PostError(err.empty() ? "Build failed." : err);
        }
        else
        {
            const bool transmit = CPacketConfigLoader::PayloadShouldTransmit(m_cfg.network.payloadFault);
            if (transmit && SendBuffer(packet, err) != 0)
            {
                PostError(err);
            }
            else
            {
                EnterCriticalSection(&m_cs);
                if (transmit)
                    ++m_sentCount;
                ++m_attemptCount;
                m_serial = static_cast<unsigned long>(static_cast<unsigned int>(serial + 1u));
                LeaveCriticalSection(&m_cs);
                PostSent(packet, serial, payloadLabel, transmit);
            }
        }

        if (limit != 0 && m_attemptCount >= limit)
            break;

        DWORD wr = WaitForSingleObject(m_stopEvent, interval);
        if (wr == WAIT_OBJECT_0)
            break; /* stop requested */
    }

    m_running = 0;
    if (m_notifyWnd)
        ::PostMessage(m_notifyWnd, WM_APP_THREAD_DONE, 0, 0);
}

#else /* !_WIN32 */

long CUdpSender::s_wsaUsers = 0;

CUdpSender::CUdpSender()
    : m_notifyWnd(0)
    , m_running(0)
    , m_sentCount(0)
    , m_attemptCount(0)
    , m_serial(0)
{
}

CUdpSender::~CUdpSender() {}
int CUdpSender::EnsureWsa(std::string& errMsg) { errMsg = "Winsock only on Windows."; return 1; }
void CUdpSender::ReleaseWsa() {}
int CUdpSender::Open(const SNetworkConfig&, std::string& errMsg) { errMsg = "Winsock only on Windows."; return 1; }
void CUdpSender::Close() {}
int CUdpSender::SendOne(const SPacketConfig&, CPacketBuilder&, unsigned long, HWND, std::string& errMsg)
{ errMsg = "Winsock only on Windows."; return 1; }
int CUdpSender::Start(const SPacketConfig&, HWND, std::string& errMsg) { errMsg = "Winsock only on Windows."; return 1; }
void CUdpSender::Stop() {}

#endif /* _WIN32 */
