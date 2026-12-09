/**
 * @file UdpPacketSim.h
 * @brief CWinApp for the UdpPacketSim MFC dialog application.
 */
#pragma once

#ifndef __AFXWIN_H__
    #error "include 'stdafx.h' before including this file for PCH"
#endif

#include "resource.h"

/**
 * @class CUdpPacketSimApp
 * @brief Application object (the only intentional global: theApp).
 */
class CUdpPacketSimApp : public CWinApp
{
public:
    CUdpPacketSimApp();

public:
    virtual BOOL InitInstance();
    DECLARE_MESSAGE_MAP()
};

extern CUdpPacketSimApp theApp;
