/**
 * @file UdpPacketSim.cpp
 * @brief Application entry.
 */
#include "stdafx.h"
#include "UdpPacketSim.h"
#include "UdpPacketSimDlg.h"
#include "Crc16.h"

#ifdef _DEBUG
#include <crtdbg.h>
#define new DEBUG_NEW
#endif

BEGIN_MESSAGE_MAP(CUdpPacketSimApp, CWinApp)
END_MESSAGE_MAP()

CUdpPacketSimApp::CUdpPacketSimApp()
{
}

CUdpPacketSimApp theApp;

BOOL CUdpPacketSimApp::InitInstance()
{
#ifdef _DEBUG
    _CrtSetDbgFlag(_CRTDBG_ALLOC_MEM_DF | _CRTDBG_LEAK_CHECK_DF);
#endif

    INITCOMMONCONTROLSEX icc;
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_WIN95_CLASSES | ICC_INTERNET_CLASSES;
    InitCommonControlsEx(&icc);

    CWinApp::InitInstance();
    AfxEnableControlContainer();
    AfxOleInit();

    /* CRC self-test early so misbuilds are obvious in the log / assert */
    if (!CCrc16::SelfTest())
    {
        AfxMessageBox(_T("CRC16 self-test failed (CCITT/MODBUS/IBM vectors)."), MB_ICONERROR);
    }

    CUdpPacketSimDlg dlg;
    m_pMainWnd = &dlg;
    INT_PTR nResponse = dlg.DoModal();
    (void)nResponse;

#ifdef _DEBUG
    _CrtDumpMemoryLeaks();
#endif
    return FALSE;
}
