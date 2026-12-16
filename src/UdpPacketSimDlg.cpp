/**
 * @file UdpPacketSimDlg.cpp
 * @brief Main dialog implementation.
 */
#include "stdafx.h"
#include "UdpPacketSim.h"
#include "UdpPacketSimDlg.h"
#include "ExcelReader.h"
#include "CsvReader.h"
#include "Crc16.h"
#include <sstream>
#include <iomanip>
#include <cstdio>
#include <cctype>

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

namespace
{
std::string CStringToUtf8(const CString& s)
{
#ifdef _UNICODE
    int len = WideCharToMultiByte(CP_UTF8, 0, s.GetString(), -1, 0, 0, 0, 0);
    if (len <= 1)
        return std::string();
    std::string out;
    out.resize(static_cast<std::size_t>(len - 1));
    WideCharToMultiByte(CP_UTF8, 0, s.GetString(), -1, &out[0], len, 0, 0);
    return out;
#else
    return std::string(s.GetString());
#endif
}

CString Utf8ToCString(const std::string& s)
{
#ifdef _UNICODE
    int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, 0, 0);
    if (len <= 1)
        return CString();
    CString out;
    LPWSTR buf = out.GetBuffer(len);
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, buf, len);
    out.ReleaseBuffer();
    return out;
#else
    return CString(s.c_str());
#endif
}

CString NowTimestamp()
{
    SYSTEMTIME st;
    GetLocalTime(&st);
    CString t;
    t.Format(_T("%02d:%02d:%02d.%03d"),
             st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
    return t;
}
} /* anonymous */

CUdpPacketSimDlg::CUdpPacketSimDlg(CWnd* pParent)
    : CDialog(CUdpPacketSimDlg::IDD, pParent)
    , m_configValid(false)
    , m_running(false)
    , m_nextSerial(0)
{
}

void CUdpPacketSimDlg::DoDataExchange(CDataExchange* pDX)
{
    CDialog::DoDataExchange(pDX);
    DDX_Control(pDX, IDC_EDIT_CONFIG_PATH, m_editPath);
    DDX_Control(pDX, IDC_BTN_BROWSE, m_btnBrowse);
    DDX_Control(pDX, IDC_BTN_LOAD, m_btnLoad);
    DDX_Control(pDX, IDC_BTN_RELOAD, m_btnReload);
    DDX_Control(pDX, IDC_IPADDRESS_DEST, m_ipDest);
    DDX_Control(pDX, IDC_EDIT_PORT, m_editPort);
    DDX_Control(pDX, IDC_EDIT_LOCALPORT, m_editLocalPort);
    DDX_Control(pDX, IDC_EDIT_INTERVAL, m_editInterval);
    DDX_Control(pDX, IDC_EDIT_COUNT, m_editCount);
    DDX_Control(pDX, IDC_COMBO_PACKETTYPE, m_comboPacketType);
    DDX_Control(pDX, IDC_COMBO_BYTEORDER, m_comboByteOrder);
    DDX_Control(pDX, IDC_COMBO_CRCSELECT, m_comboCrcSelect);
    DDX_Control(pDX, IDC_COMBO_PAYLOADFAULT, m_comboPayloadFault);
    DDX_Control(pDX, IDC_COMBO_CLIENTMODE, m_comboClientMode);
    DDX_Control(pDX, IDC_BTN_START, m_btnStart);
    DDX_Control(pDX, IDC_BTN_STOP, m_btnStop);
    DDX_Control(pDX, IDC_BTN_SENDONE, m_btnSendOne);
    DDX_Control(pDX, IDC_LIST_FIELDS, m_listFields);
    DDX_Control(pDX, IDC_EDIT_HEXDUMP, m_editHex);
    DDX_Control(pDX, IDC_LIST_LOG, m_listLog);
    DDX_Control(pDX, IDC_STATIC_STATUS, m_status);
}

BEGIN_MESSAGE_MAP(CUdpPacketSimDlg, CDialog)
    ON_BN_CLICKED(IDC_BTN_BROWSE, &CUdpPacketSimDlg::OnBnClickedBrowse)
    ON_BN_CLICKED(IDC_BTN_LOAD, &CUdpPacketSimDlg::OnBnClickedLoad)
    ON_BN_CLICKED(IDC_BTN_RELOAD, &CUdpPacketSimDlg::OnBnClickedReload)
    ON_BN_CLICKED(IDC_BTN_START, &CUdpPacketSimDlg::OnBnClickedStart)
    ON_BN_CLICKED(IDC_BTN_STOP, &CUdpPacketSimDlg::OnBnClickedStop)
    ON_BN_CLICKED(IDC_BTN_SENDONE, &CUdpPacketSimDlg::OnBnClickedSendOne)
    ON_WM_DESTROY()
    ON_MESSAGE(WM_APP_PACKET_SENT, &CUdpPacketSimDlg::OnPacketSent)
    ON_MESSAGE(WM_APP_SEND_ERROR, &CUdpPacketSimDlg::OnSendError)
    ON_MESSAGE(WM_APP_THREAD_DONE, &CUdpPacketSimDlg::OnThreadDone)
    ON_MESSAGE(WM_APP_CLIENT_LEARNED, &CUdpPacketSimDlg::OnClientLearned)
END_MESSAGE_MAP()

BOOL CUdpPacketSimDlg::OnInitDialog()
{
    CDialog::OnInitDialog();

    SetIcon(AfxGetApp()->LoadIcon(IDR_MAINFRAME), TRUE);
    SetIcon(AfxGetApp()->LoadIcon(IDR_MAINFRAME), FALSE);

    m_listFields.SetExtendedStyle(LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
    m_listFields.InsertColumn(0, _T("Field"), LVCFMT_LEFT, 110);
    m_listFields.InsertColumn(1, _T("Offset"), LVCFMT_LEFT, 60);
    m_listFields.InsertColumn(2, _T("Size"), LVCFMT_LEFT, 50);
    m_listFields.InsertColumn(3, _T("Mode"), LVCFMT_LEFT, 80);

    m_comboPacketType.AddString(_T("Control"));
    m_comboPacketType.AddString(_T("Display"));
    m_comboPacketType.SetCurSel(0);

    m_comboByteOrder.AddString(_T("Big"));
    m_comboByteOrder.AddString(_T("Little"));
    m_comboByteOrder.SetCurSel(0);

    m_comboCrcSelect.AddString(_T("Existing"));
    m_comboCrcSelect.AddString(_T("Not matching"));
    m_comboCrcSelect.SetCurSel(0); /* Existing = default */

    m_comboPayloadFault.AddString(_T("Valid"));
    m_comboPayloadFault.AddString(_T("Truncated"));
    m_comboPayloadFault.AddString(_T("WrongDataLength"));
    m_comboPayloadFault.AddString(_T("Garbage"));
    m_comboPayloadFault.SetCurSel(0);

    m_comboClientMode.AddString(_T("Configured"));
    m_comboClientMode.AddString(_T("LearnFromRx"));
    m_comboClientMode.SetCurSel(0);

    {
        CString clientPort;
        clientPort.Format(_T("%u"), static_cast<unsigned>(SNetworkConfig::kDefaultClientPort));
        m_editPort.SetWindowText(clientPort);
    }
    {
        CString bindPort;
        bindPort.Format(_T("%u"), static_cast<unsigned>(SNetworkConfig::kDefaultBindPort));
        m_editLocalPort.SetWindowText(bindPort);
    }
    m_editInterval.SetWindowText(_T("100"));
    {
        CString countDef;
        countDef.Format(_T("%u"), static_cast<unsigned>(SNetworkConfig::kDefaultPacketCount));
        m_editCount.SetWindowText(countDef);
    }
    m_ipDest.SetAddress(127, 0, 0, 1);

    m_editHex.SetWindowText(_T(""));
    m_editHex.SetLimitText(0); /* large */

    /* Default config path: PacketConfig.xlsx next to the EXE, then config\ */
    TCHAR modPath[MAX_PATH];
    GetModuleFileName(0, modPath, MAX_PATH);
    CString dir(modPath);
    int slash = dir.ReverseFind(_T('\\'));
    if (slash >= 0)
        dir = dir.Left(slash + 1);

    CString candidate = dir + _T("PacketConfig.xlsx");
    if (GetFileAttributes(candidate) == INVALID_FILE_ATTRIBUTES)
        candidate = dir + _T("config\\PacketConfig.xlsx");
    if (GetFileAttributes(candidate) == INVALID_FILE_ATTRIBUTES)
        candidate = dir + _T("..\\config\\PacketConfig.xlsx");
    m_editPath.SetWindowText(candidate);

    m_btnStart.EnableWindow(FALSE);
    m_btnSendOne.EnableWindow(FALSE);
    m_btnStop.EnableWindow(FALSE);

    if (CCrc16::SelfTest())
        AppendLog(_T("CRC self-test OK (UDP GetCRC tables CRCTblUDP1/CRCTblUDP2)."));
    else
        AppendLog(_T("CRC self-test FAILED."));

    AppendLog(_T("Role: UDP SERVER (SOCK_DGRAM + BIND). Existing app = UDP client."));
    {
        CString tip;
        tip.Format(_T("Server Bind Port default %u (required range %u..%u). Count default %u."),
                   static_cast<unsigned>(SNetworkConfig::kDefaultBindPort),
                   static_cast<unsigned>(SNetworkConfig::kDefaultBindPortMin),
                   static_cast<unsigned>(SNetworkConfig::kDefaultBindPortMax),
                   static_cast<unsigned>(SNetworkConfig::kDefaultPacketCount));
        AppendLog(tip);
    }
    AppendLog(_T("Bind Port: this simulator listens/binds here (like the real UDP server)."));
    AppendLog(_T("Client IP/Port: where sendto() delivers test packets (Configured), or LearnFromRx waits for the client first."));
    AppendLog(_T("Type: Control (AppData max 1280 B) or Display (AppData max 1024 B)."));
    AppendLog(_T("Byte order: Big = MSB-first; Little = LSB-first for multi-byte fields + CRC."));
    AppendLog(_T("CRC: Existing (UDP GetCRC, default) or Not matching (wrong CRC for client fail tests)."));
    AppendLog(_T("Payload: Valid, Truncated, WrongDataLength, or Garbage."));
    AppendLog(_T("Ready. Browse to PacketConfig.xlsx (or CSV set) and Load."));
    UpdateStatusBar(0, 0, _T(""));
    SetRunningUi(false);
    return TRUE;
}

void CUdpPacketSimDlg::OnOK()
{
    /* Enter in edit boxes should not close the dialog */
}

void CUdpPacketSimDlg::OnCancel()
{
    if (m_running)
    {
        OnBnClickedStop();
    }
    CDialog::OnCancel();
}

void CUdpPacketSimDlg::OnDestroy()
{
    if (m_running || m_sender.IsRunning())
    {
        m_sender.Stop();
        m_running = false;
    }
    m_sender.Close();
    CDialog::OnDestroy();
}

void CUdpPacketSimDlg::AppendLog(const CString& text)
{
    CString line;
    line.Format(_T("[%s] %s"), NowTimestamp().GetString(), text.GetString());
    int idx = m_listLog.AddString(line);
    m_listLog.SetCurSel(idx);
}

void CUdpPacketSimDlg::UpdateStatusBar(unsigned long sent, unsigned long serial, const CString& err)
{
    CString s;
    s.Format(_T("Sent: %lu   Serial: %lu   %s"),
             sent, serial, err.IsEmpty() ? _T("OK") : err.GetString());
    m_status.SetWindowText(s);
}

void CUdpPacketSimDlg::SetRunningUi(bool running)
{
    m_running = running;
    const BOOL en = running ? FALSE : TRUE;
    m_editPath.EnableWindow(en);
    m_btnBrowse.EnableWindow(en);
    m_btnLoad.EnableWindow(en);
    m_btnReload.EnableWindow(en);
    m_ipDest.EnableWindow(en);
    m_editPort.EnableWindow(en);
    m_editLocalPort.EnableWindow(en);
    m_editInterval.EnableWindow(en);
    m_editCount.EnableWindow(en);
    m_comboPacketType.EnableWindow(en);
    m_comboByteOrder.EnableWindow(en);
    m_comboCrcSelect.EnableWindow(en);
    m_comboPayloadFault.EnableWindow(en);
    m_comboClientMode.EnableWindow(en);

    m_btnStart.EnableWindow((!running && m_configValid) ? TRUE : FALSE);
    m_btnSendOne.EnableWindow((!running && m_configValid) ? TRUE : FALSE);
    m_btnStop.EnableWindow(running ? TRUE : FALSE);
}

void CUdpPacketSimDlg::SetIpFromString(const std::string& ip)
{
    unsigned int a = 127, b = 0, c = 0, d = 1;
    if (std::sscanf(ip.c_str(), "%u.%u.%u.%u", &a, &b, &c, &d) == 4)
        m_ipDest.SetAddress(static_cast<BYTE>(a), static_cast<BYTE>(b),
                            static_cast<BYTE>(c), static_cast<BYTE>(d));
}

std::string CUdpPacketSimDlg::GetIpString() const
{
    BYTE a = 0, b = 0, c = 0, d = 0;
    const_cast<CIPAddressCtrl&>(m_ipDest).GetAddress(a, b, c, d);
    char buf[32];
    std::sprintf(buf, "%u.%u.%u.%u",
                 static_cast<unsigned>(a), static_cast<unsigned>(b),
                 static_cast<unsigned>(c), static_cast<unsigned>(d));
    return std::string(buf);
}

CString CUdpPacketSimDlg::GetWindowTextUtf(CWnd& w)
{
    CString s;
    w.GetWindowText(s);
    return s;
}

void CUdpPacketSimDlg::PopulateFieldsFromConfig()
{
    m_listFields.DeleteAllItems();
    for (std::size_t i = 0; i < m_config.fields.size(); ++i)
    {
        const SPacketField& f = m_config.fields[i];
        CString name = Utf8ToCString(f.fieldName);
        int row = m_listFields.InsertItem(static_cast<int>(i), name);
        CString off, sz, mode;
        off.Format(_T("%u"), f.offsetInPacket);
        sz.Format(_T("%u"), f.sizeBytes);
        mode = Utf8ToCString(CPacketConfigLoader::FieldModeToString(f.mode));
        m_listFields.SetItemText(row, 1, off);
        m_listFields.SetItemText(row, 2, sz);
        m_listFields.SetItemText(row, 3, mode);
    }

    SetIpFromString(m_config.network.destIp);
    CString tmp;
    tmp.Format(_T("%u"), static_cast<unsigned>(m_config.network.destPort));
    m_editPort.SetWindowText(tmp);
    tmp.Format(_T("%u"), static_cast<unsigned>(m_config.network.localPort));
    m_editLocalPort.SetWindowText(tmp);
    tmp.Format(_T("%u"), m_config.network.intervalMs);
    m_editInterval.SetWindowText(tmp);
    tmp.Format(_T("%u"), m_config.network.packetCount);
    m_editCount.SetWindowText(tmp);

    m_comboPacketType.SetCurSel(m_config.network.packetType == PacketType_Display ? 1 : 0);
    m_comboByteOrder.SetCurSel(m_config.network.byteOrder == ByteOrder_Little ? 1 : 0);
    m_comboCrcSelect.SetCurSel(m_config.network.crcSelect == CrcSelect_NotMatching ? 1 : 0);
    {
        int payloadSel = 0;
        switch (m_config.network.payloadFault)
        {
        case PayloadFault_Truncated: payloadSel = 1; break;
        case PayloadFault_WrongDataLength: payloadSel = 2; break;
        case PayloadFault_Garbage: payloadSel = 3; break;
        case PayloadFault_BadCrc:
            /* Legacy sheet value: map to Valid payload + Not matching CRC */
            m_config.network.crcSelect = CrcSelect_NotMatching;
            m_comboCrcSelect.SetCurSel(1);
            payloadSel = 0;
            break;
        case PayloadFault_Valid:
        default: payloadSel = 0; break;
        }
        m_comboPayloadFault.SetCurSel(payloadSel);
    }
    m_comboClientMode.SetCurSel(m_config.network.clientAddrMode == ClientAddr_LearnFromRx ? 1 : 0);
    m_config.network.crcMode = CrcMode_UDP;
}

void CUdpPacketSimDlg::ApplyUiOverridesToConfig()
{
    m_config.network.destIp = GetIpString();

    unsigned int v = 0;
    CPacketConfigLoader::ParseUInt(CStringToUtf8(GetWindowTextUtf(m_editPort)), v);
    if (v >= 1 && v <= 65535)
        m_config.network.destPort = static_cast<unsigned short>(v);

    v = 0;
    CPacketConfigLoader::ParseUInt(CStringToUtf8(GetWindowTextUtf(m_editLocalPort)), v);
    if (v <= 65535)
        m_config.network.localPort = static_cast<unsigned short>(v);

    v = 100;
    CPacketConfigLoader::ParseUInt(CStringToUtf8(GetWindowTextUtf(m_editInterval)), v);
    m_config.network.intervalMs = (v == 0) ? 1 : v;

    v = 0;
    CPacketConfigLoader::ParseUInt(CStringToUtf8(GetWindowTextUtf(m_editCount)), v);
    m_config.network.packetCount = v;

    int sel = m_comboPacketType.GetCurSel();
    m_config.network.packetType = (sel == 1) ? PacketType_Display : PacketType_Control;
    sel = m_comboByteOrder.GetCurSel();
    m_config.network.byteOrder = (sel == 1) ? ByteOrder_Little : ByteOrder_Big;
    sel = m_comboCrcSelect.GetCurSel();
    m_config.network.crcSelect = (sel == 1) ? CrcSelect_NotMatching : CrcSelect_Existing;
    sel = m_comboPayloadFault.GetCurSel();
    if (sel < 0) sel = 0;
    switch (sel)
    {
    case 1: m_config.network.payloadFault = PayloadFault_Truncated; break;
    case 2: m_config.network.payloadFault = PayloadFault_WrongDataLength; break;
    case 3: m_config.network.payloadFault = PayloadFault_Garbage; break;
    case 0:
    default: m_config.network.payloadFault = PayloadFault_Valid; break;
    }
    sel = m_comboClientMode.GetCurSel();
    m_config.network.clientAddrMode = (sel == 1) ? ClientAddr_LearnFromRx : ClientAddr_Configured;
    m_config.network.crcMode = CrcMode_UDP;
}

void CUdpPacketSimDlg::ShowHexDump(const std::vector<BYTE>& bytes)
{
    std::ostringstream oss;
    oss << std::hex << std::setfill('0') << std::uppercase;
    for (std::size_t i = 0; i < bytes.size(); ++i)
    {
        if ((i % 16) == 0)
        {
            if (i != 0)
                oss << "\r\n";
            oss << std::setw(4) << i << " :";
        }
        oss << ' ' << std::setw(2) << static_cast<unsigned>(bytes[i]);
    }
    if (!bytes.empty())
        oss << "\r\n";
    oss << "len=" << std::dec << bytes.size() << " bytes";
    m_editHex.SetWindowText(Utf8ToCString(oss.str()));
}

bool CUdpPacketSimDlg::LoadConfigPath(const CString& path)
{
    std::string pathUtf = CStringToUtf8(path);
    std::string err;
    SheetGrid net, pkt, map;
    int rc = -1;

    /* Prefer Excel for .xlsx; fall back to CSV on any failure. */
    bool tryExcel = false;
    {
        std::string lower = pathUtf;
        for (std::size_t i = 0; i < lower.size(); ++i)
            lower[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(lower[i])));
        if (lower.size() >= 5 && lower.substr(lower.size() - 5) == ".xlsx")
            tryExcel = true;
        if (lower.size() >= 4 && lower.substr(lower.size() - 4) == ".xls")
            tryExcel = true;
    }

    if (tryExcel)
    {
        CExcelSheetReader excel;
        AppendLog(_T("Opening with Excel COM..."));
        rc = excel.Open(pathUtf, err);
        if (rc == 0)
        {
            if (excel.ReadSheet("Network", net, err) == 0
                && excel.ReadSheet("PacketConfig", pkt, err) == 0
                && excel.ReadSheet("DataMap", map, err) == 0)
            {
                AppendLog(_T("Excel sheets read OK."));
            }
            else
            {
                AppendLog(Utf8ToCString("Excel ReadSheet failed: " + err));
                rc = -1;
            }
            excel.Close();
        }
        else
        {
            AppendLog(Utf8ToCString("Excel open failed: " + err + " — trying CSV fallback."));
            rc = -1;
        }
    }

    if (rc != 0)
    {
        CCsvSheetReader csv;
        rc = csv.Open(pathUtf, err);
        if (rc != 0)
        {
            AfxMessageBox(Utf8ToCString(err), MB_ICONERROR);
            AppendLog(Utf8ToCString(err));
            m_configValid = false;
            SetRunningUi(false);
            return false;
        }
        if (csv.ReadSheet("Network", net, err) != 0
            || csv.ReadSheet("PacketConfig", pkt, err) != 0
            || csv.ReadSheet("DataMap", map, err) != 0)
        {
            csv.Close();
            AfxMessageBox(Utf8ToCString(err), MB_ICONERROR);
            AppendLog(Utf8ToCString(err));
            m_configValid = false;
            SetRunningUi(false);
            return false;
        }
        csv.Close();
        AppendLog(_T("CSV sheets read OK."));
    }

    SPacketConfig cfg;
    rc = CPacketConfigLoader::LoadFromSheets(net, pkt, map, cfg, err);
    if (rc != 0)
    {
        AfxMessageBox(Utf8ToCString(err), MB_ICONERROR);
        AppendLog(Utf8ToCString(err));
        m_configValid = false;
        SetRunningUi(false);
        return false;
    }

    m_config = cfg;
    m_builder.SetConfig(m_config);
    m_nextSerial = 0;
    for (std::size_t i = 0; i < m_config.fields.size(); ++i)
    {
        if (m_config.fields[i].fieldId == FieldId_SerialNumber)
        {
            m_nextSerial = m_config.fields[i].fixedValue;
            break;
        }
    }

    m_configValid = true;
    PopulateFieldsFromConfig();

    CString summary;
    summary.Format(_T("Loaded OK. Total=%u AppData@%u size=%u CRC@%u (%s)."),
                   m_config.totalPacketSize,
                   m_config.appDataOffset,
                   m_config.appDataSize,
                   m_config.crcOffset,
                   Utf8ToCString(CPacketConfigLoader::PacketTypeToString(m_config.network.packetType)).GetString());
    AppendLog(summary);

    for (std::size_t w = 0; w < m_config.warnings.size(); ++w)
        AppendLog(Utf8ToCString(std::string("WARN: ") + m_config.warnings[w]));

    SetRunningUi(false);
    return true;
}

void CUdpPacketSimDlg::OnBnClickedBrowse()
{
    CFileDialog dlg(TRUE,
                    _T("xlsx"),
                    0,
                    OFN_FILEMUSTEXIST | OFN_HIDEREADONLY,
                    _T("Packet config (*.xlsx;*.csv)|*.xlsx;*.csv|Excel (*.xlsx)|*.xlsx|CSV (*.csv)|*.csv|All (*.*)|*.*||"),
                    this);
    if (dlg.DoModal() == IDOK)
    {
        m_editPath.SetWindowText(dlg.GetPathName());
    }
}

void CUdpPacketSimDlg::OnBnClickedLoad()
{
    CString path = GetWindowTextUtf(m_editPath);
    if (path.IsEmpty())
    {
        AfxMessageBox(_T("Please choose a config file."), MB_ICONWARNING);
        return;
    }
    LoadConfigPath(path);
}

void CUdpPacketSimDlg::OnBnClickedReload()
{
    OnBnClickedLoad();
}

void CUdpPacketSimDlg::OnBnClickedStart()
{
    if (!m_configValid)
        return;

    ApplyUiOverridesToConfig();
    std::string err;
    if (CPacketConfigLoader::ValidateAndLayout(m_config, err) != 0)
    {
        AfxMessageBox(Utf8ToCString(err), MB_ICONERROR);
        AppendLog(Utf8ToCString(err));
        return;
    }
    PopulateFieldsFromConfig();

    m_sender.Close();
    if (m_sender.Open(m_config.network, err) != 0)
    {
        AfxMessageBox(Utf8ToCString(err), MB_ICONERROR);
        AppendLog(Utf8ToCString(err));
        return;
    }

    m_builder.SetConfig(m_config);
    m_sender.SetNextSerial(m_nextSerial);

    if (m_sender.Start(m_config, m_hWnd, err) != 0)
    {
        AfxMessageBox(Utf8ToCString(err), MB_ICONERROR);
        AppendLog(Utf8ToCString(err));
        return;
    }

    SetRunningUi(true);
    {
        CString line;
        line.Format(_T("UDP SERVER bound :%u -> client %s:%u  crc=%s  payload=%s  clientAddr=%s  count=%u"),
                    static_cast<unsigned>(m_config.network.localPort),
                    Utf8ToCString(m_config.network.destIp).GetString(),
                    static_cast<unsigned>(m_config.network.destPort),
                    Utf8ToCString(CPacketConfigLoader::CrcSelectToString(m_config.network.crcSelect)).GetString(),
                    Utf8ToCString(CPacketConfigLoader::PayloadFaultToString(m_config.network.payloadFault)).GetString(),
                    Utf8ToCString(CPacketConfigLoader::ClientAddrModeToString(m_config.network.clientAddrMode)).GetString(),
                    m_config.network.packetCount);
        AppendLog(line);
    }
}

void CUdpPacketSimDlg::OnBnClickedStop()
{
    AppendLog(_T("Stopping..."));
    m_sender.Stop();
    SetRunningUi(false);
    AppendLog(_T("Stopped."));
}

void CUdpPacketSimDlg::OnBnClickedSendOne()
{
    if (!m_configValid)
        return;

    ApplyUiOverridesToConfig();
    std::string err;
    if (CPacketConfigLoader::ValidateAndLayout(m_config, err) != 0)
    {
        AfxMessageBox(Utf8ToCString(err), MB_ICONERROR);
        AppendLog(Utf8ToCString(err));
        return;
    }

    {
        CString line;
        line.Format(_T("Send One from bound :%u -> client %s:%u  serial=%lu  crc=%s  payload=%s"),
                    static_cast<unsigned>(m_config.network.localPort),
                    Utf8ToCString(m_config.network.destIp).GetString(),
                    static_cast<unsigned>(m_config.network.destPort),
                    m_nextSerial,
                    Utf8ToCString(CPacketConfigLoader::CrcSelectToString(m_config.network.crcSelect)).GetString(),
                    Utf8ToCString(CPacketConfigLoader::PayloadFaultToString(m_config.network.payloadFault)).GetString());
        AppendLog(line);
    }

    if (m_sender.SendOne(m_config, m_builder, m_nextSerial, m_hWnd, err) != 0)
    {
        AppendLog(Utf8ToCString(err));
        UpdateStatusBar(m_sender.SentCount(), m_nextSerial, Utf8ToCString(err));
        return;
    }
    m_nextSerial = static_cast<unsigned long>(static_cast<unsigned int>(m_nextSerial + 1u));
}

LRESULT CUdpPacketSimDlg::OnPacketSent(WPARAM, LPARAM lParam)
{
    SPacketSentInfo* info = reinterpret_cast<SPacketSentInfo*>(lParam);
    if (!info)
        return 0;

    ShowHexDump(info->bytes);
    m_nextSerial = static_cast<unsigned long>(static_cast<unsigned int>(info->serial + 1u));
    UpdateStatusBar(info->sentCount, info->serial, _T(""));

    CString peer = Utf8ToCString(info->peerEndpoint);
    if (peer.IsEmpty())
    {
        peer.Format(_T("%s:%u"),
                    Utf8ToCString(m_config.network.destIp).GetString(),
                    static_cast<unsigned>(m_config.network.destPort));
    }
    const char* fault = info->faultLabel.empty()
                            ? CPacketConfigLoader::PayloadFaultToString(m_config.network.payloadFault)
                            : info->faultLabel.c_str();
    CString line;
    line.Format(_T("TX #%lu  serverBind=:%u  client=%s  serial=%lu  len=%u  %s  type=%s"),
                info->sentCount,
                static_cast<unsigned>(info->bindPort ? info->bindPort : m_config.network.localPort),
                peer.GetString(),
                info->serial,
                static_cast<unsigned>(info->bytes.size()),
                Utf8ToCString(fault).GetString(),
                Utf8ToCString(CPacketConfigLoader::PacketTypeToString(m_config.network.packetType)).GetString());
    AppendLog(line);

    delete info;
    return 0;
}

LRESULT CUdpPacketSimDlg::OnSendError(WPARAM, LPARAM lParam)
{
    SPacketSentInfo* info = reinterpret_cast<SPacketSentInfo*>(lParam);
    if (!info)
        return 0;
    CString err = Utf8ToCString(info->error);
    CString line;
    line.Format(_T("ERROR  serverBind=:%u  client=%s  serial=%lu  %s"),
                static_cast<unsigned>(info->bindPort ? info->bindPort : m_config.network.localPort),
                info->peerEndpoint.empty()
                    ? Utf8ToCString(m_config.network.destIp).GetString()
                    : Utf8ToCString(info->peerEndpoint).GetString(),
                info->serial,
                err.GetString());
    AppendLog(line);
    UpdateStatusBar(info->sentCount, info->serial, err);
    delete info;
    return 0;
}

LRESULT CUdpPacketSimDlg::OnThreadDone(WPARAM, LPARAM)
{
    SetRunningUi(false);
    AppendLog(_T("Worker thread finished."));
    return 0;
}

LRESULT CUdpPacketSimDlg::OnClientLearned(WPARAM, LPARAM lParam)
{
    SPacketSentInfo* info = reinterpret_cast<SPacketSentInfo*>(lParam);
    if (!info)
        return 0;
    CString line;
    line.Format(_T("Client learned via RX on bind :%u -> %s  (will sendto this peer)"),
                static_cast<unsigned>(info->bindPort),
                Utf8ToCString(info->peerEndpoint).GetString());
    AppendLog(line);
    delete info;
    return 0;
}
