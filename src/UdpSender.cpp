/**
 * @file UdpSender.cpp
 * @brief UDP server BIND + sendto client (valid / invalid payloads).
 */
#include "UdpSender.h"
#include "Crc16.h"

#ifdef _WIN32

#include <process.h>
#include <ws2tcpip.h>
#include <cstdio>
#include <cstring>

#pragma comment(lib, "ws2_32.lib")

long CUdpSender::s_wsaUsers = 0;

CUdpSender::CUdpSender()
    : m_sock(INVALID_SOCKET)
    , m_stopEvent(0)
    , m_thread(0)
    , m_csInit(false)
    , m_havePeer(false)
    , m_notifyWnd(0)
    , m_running(0)
    , m_sentCount(0)
    , m_serial(0)
    , m_boundPort(0)
{
    memset(&m_peer, 0, sizeof(m_peer));
    InitializeCriticalSection(&m_cs);
    m_csInit = true;
    m_stopEvent = CreateEvent(0, TRUE, FALSE, 0);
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

std::string CUdpSender::PeerEndpoint() const
{
#ifdef _WIN32
    if (!m_havePeer)
        return std::string("(no client yet)");
    char buf[64];
    unsigned long a = ntohl(m_peer.sin_addr.s_addr);
    std::sprintf(buf, "%u.%u.%u.%u:%u",
                 static_cast<unsigned>((a >> 24) & 0xff),
                 static_cast<unsigned>((a >> 16) & 0xff),
                 static_cast<unsigned>((a >> 8) & 0xff),
                 static_cast<unsigned>(a & 0xff),
                 static_cast<unsigned>(ntohs(m_peer.sin_port)));
    return std::string(buf);
#else
    return std::string();
#endif
}

int CUdpSender::Open(const SNetworkConfig& net, std::string& errMsg)
{
    Close();
    if (EnsureWsa(errMsg) != 0)
        return 1;

    if (net.localPort < SNetworkConfig::kDefaultBindPortMin
        || net.localPort > SNetworkConfig::kDefaultBindPortMax)
    {
        char buf[128];
        std::sprintf(buf, "Server BIND port must be %u..%u.",
                     static_cast<unsigned>(SNetworkConfig::kDefaultBindPortMin),
                     static_cast<unsigned>(SNetworkConfig::kDefaultBindPortMax));
        errMsg = buf;
        ReleaseWsa();
        return 2;
    }

    if (net.clientAddrMode == ClientAddr_Configured)
    {
        if (net.destPort < 1 || net.destPort > 65535)
        {
            errMsg = "Client DestPort must be in 1..65535.";
            ReleaseWsa();
            return 3;
        }
        unsigned long addr = inet_addr(net.destIp.c_str());
        if (addr == INADDR_NONE || net.destIp.empty())
        {
            errMsg = "Invalid client DestIP: " + net.destIp;
            ReleaseWsa();
            return 4;
        }
    }

    m_sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (m_sock == INVALID_SOCKET)
    {
        char buf[64];
        std::sprintf(buf, "socket(SOCK_DGRAM) failed (%d).", WSAGetLastError());
        errMsg = buf;
        ReleaseWsa();
        return 5;
    }

    BOOL reuse = TRUE;
    setsockopt(m_sock, SOL_SOCKET, SO_REUSEADDR,
               reinterpret_cast<const char*>(&reuse), sizeof(reuse));

    sockaddr_in local;
    memset(&local, 0, sizeof(local));
    local.sin_family = AF_INET;
    local.sin_addr.s_addr = htonl(INADDR_ANY);
    local.sin_port = htons(net.localPort);
    if (bind(m_sock, reinterpret_cast<sockaddr*>(&local), sizeof(local)) != 0)
    {
        char buf[96];
        std::sprintf(buf, "bind(UDP server port %u) failed (%d).",
                     static_cast<unsigned>(net.localPort), WSAGetLastError());
        errMsg = buf;
        closesocket(m_sock);
        m_sock = INVALID_SOCKET;
        ReleaseWsa();
        return 6;
    }

    m_boundPort = net.localPort;
    m_havePeer = false;
    memset(&m_peer, 0, sizeof(m_peer));

    if (net.clientAddrMode == ClientAddr_Configured)
    {
        m_peer.sin_family = AF_INET;
        m_peer.sin_port = htons(net.destPort);
        m_peer.sin_addr.s_addr = inet_addr(net.destIp.c_str());
        m_havePeer = true;
    }

    m_cfg.network = net;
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
    m_havePeer = false;
    m_boundPort = 0;
}

int CUdpSender::EnsurePeer(std::string& errMsg)
{
    if (m_havePeer)
    {
        errMsg.clear();
        return 0;
    }

    if (m_cfg.network.clientAddrMode != ClientAddr_LearnFromRx)
    {
        errMsg = "No client address configured.";
        return 1;
    }

    /* Wait for first datagram from the existing UDP client (learn peer). */
    char scratch[2048];
    const int kMaxWaitMs = 60000;
    int waited = 0;
    while (waited < kMaxWaitMs)
    {
        if (m_stopEvent && WaitForSingleObject(m_stopEvent, 0) == WAIT_OBJECT_0)
        {
            errMsg = "Stopped while waiting for client on bound server port.";
            return 2;
        }

        fd_set fds;
        FD_ZERO(&fds);
        FD_SET(m_sock, &fds);
        timeval tv;
        tv.tv_sec = 0;
        tv.tv_usec = 200000; /* 200 ms */
        int sel = select(0, &fds, 0, 0, &tv);
        waited += 200;
        if (sel == 0)
            continue;
        if (sel < 0)
        {
            char buf[64];
            std::sprintf(buf, "select() failed (%d).", WSAGetLastError());
            errMsg = buf;
            return 3;
        }

        sockaddr_in from;
        int fromLen = sizeof(from);
        int n = recvfrom(m_sock, scratch, sizeof(scratch), 0,
                         reinterpret_cast<sockaddr*>(&from), &fromLen);
        if (n == SOCKET_ERROR)
        {
            int e = WSAGetLastError();
            if (e == WSAEWOULDBLOCK)
                continue;
            char buf[64];
            std::sprintf(buf, "recvfrom failed (%d).", e);
            errMsg = buf;
            return 4;
        }

        m_peer = from;
        m_havePeer = true;
        if (m_notifyWnd)
        {
            SPacketSentInfo* info = new SPacketSentInfo();
            info->bindPort = m_boundPort;
            info->peerEndpoint = PeerEndpoint();
            info->faultLabel = "LearnFromRx";
            ::PostMessage(m_notifyWnd, WM_APP_CLIENT_LEARNED, 0, reinterpret_cast<LPARAM>(info));
        }
        errMsg.clear();
        return 0;
    }

    errMsg = "Timed out waiting for UDP client (LearnFromRx). Is the client sending to this server port?";
    return 5;
}

void CUdpSender::PreparePacket(CPacketBuilder& builder, const SPacketConfig& cfg,
                               unsigned long serial, std::vector<BYTE>& packet,
                               std::string& faultLabel, std::string& errMsg)
{
    errMsg.clear();
    faultLabel = std::string(CPacketConfigLoader::PayloadFaultToString(cfg.network.payloadFault))
                 + "+" + CPacketConfigLoader::CrcSelectToString(cfg.network.crcSelect);

    if (builder.Build(cfg, serial, packet) != 0)
    {
        errMsg = builder.LastError().empty() ? "Packet build failed." : builder.LastError();
        return;
    }

    /* Body / layout faults (not CRC — that is controlled by crcSelect). */
    if (cfg.network.payloadFault != PayloadFault_Valid
        && cfg.network.payloadFault != PayloadFault_BadCrc)
    {
        CPacketConfigLoader::ApplyPayloadFault(packet, cfg, cfg.network.payloadFault);
    }

    /* CRC: Existing = keep GetCRC; Not matching = force wrong trailer. */
    if (cfg.network.crcSelect == CrcSelect_NotMatching
        || cfg.network.payloadFault == PayloadFault_BadCrc)
    {
        CPacketConfigLoader::ApplyPayloadFault(packet, cfg, PayloadFault_BadCrc);
    }
    else if (cfg.network.payloadFault == PayloadFault_Valid)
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
        if (!CCrc16::ValidatePacket(&packet[0], packet.size(), crcStart, crcLen, cfg.crcOffset,
                                    cfg.network.byteOrder == ByteOrder_Big))
        {
            errMsg = "CRC validation failed for Existing CRC + Valid payload.";
            return;
        }
    }
    errMsg.clear();
}

int CUdpSender::SendBuffer(const std::vector<BYTE>& buf, std::string& errMsg)
{
    if (m_sock == INVALID_SOCKET)
    {
        errMsg = "Socket is not open (server not bound).";
        return 1;
    }
    if (!m_havePeer)
    {
        errMsg = "No client peer for sendto().";
        return 2;
    }

    int n = sendto(m_sock,
                   reinterpret_cast<const char*>(buf.empty() ? 0 : &buf[0]),
                   static_cast<int>(buf.size()),
                   0,
                   reinterpret_cast<sockaddr*>(&m_peer),
                   sizeof(m_peer));
    if (n == SOCKET_ERROR)
    {
        char bufErr[80];
        std::sprintf(bufErr, "sendto(client) failed, WSAGetLastError=%d", WSAGetLastError());
        errMsg = bufErr;
        return 3;
    }
    errMsg.clear();
    return 0;
}

void CUdpSender::PostSent(const std::vector<BYTE>& buf, unsigned long serial, const std::string& faultLabel)
{
    if (!m_notifyWnd)
        return;
    SPacketSentInfo* info = new SPacketSentInfo();
    info->sentCount = m_sentCount;
    info->serial = serial;
    info->bytes = buf;
    info->faultLabel = faultLabel;
    info->peerEndpoint = PeerEndpoint();
    info->bindPort = m_boundPort;
    ::PostMessage(m_notifyWnd, WM_APP_PACKET_SENT, 0, reinterpret_cast<LPARAM>(info));
}

void CUdpSender::PostError(const std::string& err)
{
    if (!m_notifyWnd)
        return;
    SPacketSentInfo* info = new SPacketSentInfo();
    info->sentCount = m_sentCount;
    info->serial = m_serial;
    info->error = err;
    info->peerEndpoint = PeerEndpoint();
    info->bindPort = m_boundPort;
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

    if (EnsurePeer(errMsg) != 0)
        return 5;

    std::vector<BYTE> packet;
    std::string faultLabel;
    PreparePacket(builder, cfg, serial, packet, faultLabel, errMsg);
    if (!errMsg.empty())
        return 2;

    if (SendBuffer(packet, errMsg) != 0)
        return 3;

    ++m_sentCount;
    m_serial = serial;
    PostSent(packet, serial, faultLabel);
    return 0;
}

int CUdpSender::Start(const SPacketConfig& cfg, HWND notifyWnd, std::string& errMsg)
{
    if (m_running)
    {
        errMsg = "Already running.";
        return 1;
    }

    Stop();

    m_cfg = cfg;
    m_notifyWnd = notifyWnd;
    m_builder.SetConfig(cfg);

    if (m_sock == INVALID_SOCKET)
    {
        if (Open(cfg.network, errMsg) != 0)
            return 2;
    }

    ResetEvent(m_stopEvent);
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
        DWORD waitMs = m_cfg.network.intervalMs + 2000;
        if (waitMs < 5000)
            waitMs = 5000;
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
    const unsigned int limit = m_cfg.network.packetCount;

    std::string err;
    if (EnsurePeer(err) != 0)
    {
        PostError(err);
        m_running = 0;
        if (m_notifyWnd)
            ::PostMessage(m_notifyWnd, WM_APP_THREAD_DONE, 0, 0);
        return;
    }

    while (m_running)
    {
        std::vector<BYTE> packet;
        unsigned long serial = m_serial;
        std::string faultLabel;
        PreparePacket(m_builder, m_cfg, serial, packet, faultLabel, err);
        if (!err.empty())
        {
            PostError(err);
        }
        else if (SendBuffer(packet, err) != 0)
        {
            PostError(err);
        }
        else
        {
            EnterCriticalSection(&m_cs);
            ++m_sentCount;
            m_serial = static_cast<unsigned long>(static_cast<unsigned int>(serial + 1u));
            LeaveCriticalSection(&m_cs);
            PostSent(packet, serial, faultLabel);
        }

        if (limit != 0 && m_sentCount >= limit)
            break;

        DWORD wr = WaitForSingleObject(m_stopEvent, interval);
        if (wr == WAIT_OBJECT_0)
            break;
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
    , m_serial(0)
    , m_boundPort(0)
{
}

CUdpSender::~CUdpSender() {}
std::string CUdpSender::PeerEndpoint() const { return std::string(); }
int CUdpSender::EnsureWsa(std::string& errMsg) { errMsg = "Winsock only on Windows."; return 1; }
void CUdpSender::ReleaseWsa() {}
int CUdpSender::Open(const SNetworkConfig&, std::string& errMsg) { errMsg = "Winsock only on Windows."; return 1; }
void CUdpSender::Close() {}
int CUdpSender::SendOne(const SPacketConfig&, CPacketBuilder&, unsigned long, HWND, std::string& errMsg)
{ errMsg = "Winsock only on Windows."; return 1; }
int CUdpSender::Start(const SPacketConfig&, HWND, std::string& errMsg) { errMsg = "Winsock only on Windows."; return 1; }
void CUdpSender::Stop() {}

#endif /* _WIN32 */
