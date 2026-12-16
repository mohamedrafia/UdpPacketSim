/**
 * @file UdpPacketSimDlg.h
 * @brief Main dialog: load Excel/CSV config, build packets, send UDP.
 */
#pragma once

#include "PacketConfig.h"
#include "PacketBuilder.h"
#include "UdpSender.h"
#include "resource.h"

/**
 * @class CUdpPacketSimDlg
 * @brief Dialog-based UI for UdpPacketSim.
 *
 * Worker thread updates arrive via WM_APP_PACKET_SENT / WM_APP_SEND_ERROR /
 * WM_APP_THREAD_DONE only — never direct UI calls from the sender thread.
 */
class CUdpPacketSimDlg : public CDialog
{
public:
    explicit CUdpPacketSimDlg(CWnd* pParent = 0);

    enum { IDD = IDD_UDPPACKETSIM_DIALOG };

protected:
    virtual void DoDataExchange(CDataExchange* pDX);
    virtual BOOL OnInitDialog();
    virtual void OnOK();
    virtual void OnCancel();

    afx_msg void OnBnClickedBrowse();
    afx_msg void OnBnClickedLoad();
    afx_msg void OnBnClickedReload();
    afx_msg void OnBnClickedStart();
    afx_msg void OnBnClickedStop();
    afx_msg void OnBnClickedSendOne();
    afx_msg void OnDestroy();
    afx_msg LRESULT OnPacketSent(WPARAM wParam, LPARAM lParam);
    afx_msg LRESULT OnSendError(WPARAM wParam, LPARAM lParam);
    afx_msg LRESULT OnThreadDone(WPARAM wParam, LPARAM lParam);
    afx_msg LRESULT OnClientLearned(WPARAM wParam, LPARAM lParam);
    DECLARE_MESSAGE_MAP()

private:
    CEdit m_editPath;
    CButton m_btnBrowse;
    CButton m_btnLoad;
    CButton m_btnReload;
    CIPAddressCtrl m_ipDest;
    CEdit m_editPort;
    CEdit m_editLocalPort;
    CEdit m_editInterval;
    CEdit m_editCount;
    CComboBox m_comboPacketType;
    CComboBox m_comboByteOrder;
    CComboBox m_comboCrcSelect;
    CComboBox m_comboPayloadFault;
    CComboBox m_comboClientMode;
    CButton m_btnStart;
    CButton m_btnStop;
    CButton m_btnSendOne;
    CListCtrl m_listFields;
    CEdit m_editHex;
    CListBox m_listLog;
    CStatic m_status;

    SPacketConfig m_config;
    CPacketBuilder m_builder;
    CUdpSender m_sender;
    bool m_configValid;
    bool m_running;
    unsigned long m_nextSerial;

    void AppendLog(const CString& text);
    void SetRunningUi(bool running);
    void PopulateFieldsFromConfig();
    void ApplyUiOverridesToConfig();
    void UpdateStatusBar(unsigned long sent, unsigned long serial, const CString& err);
    void ShowHexDump(const std::vector<BYTE>& bytes);
    bool LoadConfigPath(const CString& path);
    CString GetWindowTextUtf(CWnd& w);
    void SetIpFromString(const std::string& ip);
    std::string GetIpString() const;
};
