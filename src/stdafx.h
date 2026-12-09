/**
 * @file stdafx.h
 * @brief Precompiled header for the MFC dialog application.
 *
 * MFC requires that <Windows.h> is NOT included before <afxwin.h>.
 * Winsock2 is pulled in AFTER MFC, with _WINSOCKAPI_ blocking the old
 * winsock.h that windows.h would otherwise include.
 */
#pragma once

#ifndef VC_EXTRALEAN
#define VC_EXTRALEAN
#endif

#include "targetver.h"

#define _ATL_CSTRING_EXPLICIT_CONSTRUCTORS

/* Block winsock.h so afxwin -> windows.h does not pull the old stack. */
#ifndef _WINSOCKAPI_
#define _WINSOCKAPI_
#endif

#include <afxwin.h>
#include <afxext.h>
#include <afxdisp.h>
#include <afxdtctl.h>
#ifndef _AFX_NO_AFXCMN_SUPPORT
#include <afxcmn.h>
#endif

/* Winsock2 must come after MFC headers. */
#include <winsock2.h>
#include <ws2tcpip.h>

#include <string>
#include <vector>
#include <map>
