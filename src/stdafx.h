/**
 * @file stdafx.h
 * @brief Precompiled header for the MFC dialog application (VS2010+ / VS2017).
 *
 * Include order matters for MFC + Winsock2:
 *  - Do NOT #include <Windows.h> (or winsock2.h) before <afxwin.h>
 *    → "WINDOWS.H already included"
 *  - Do NOT #define _WINSOCKAPI_ without including winsock2.h
 *    → "MFC requires use of Winsock2.h"
 *  - Use WIN32_LEAN_AND_MEAN / VC_EXTRALEAN so MFC's windows.h does not
 *    pull in the old winsock.h, then include winsock2.h AFTER MFC.
 */
#pragma once

#ifndef VC_EXTRALEAN
#define VC_EXTRALEAN
#endif

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include "targetver.h"

#define _ATL_CSTRING_EXPLICIT_CONSTRUCTORS

/* MFC first — never pull Windows.h / Winsock in before this. */
#include <afxwin.h>
#include <afxext.h>
#include <afxdisp.h>
#include <afxdtctl.h>
#ifndef _AFX_NO_AFXCMN_SUPPORT
#include <afxcmn.h>
#endif

/* Winsock2 after MFC (LEAN_AND_MEAN kept old winsock.h out of windows.h). */
#include <winsock2.h>
#include <ws2tcpip.h>

#include <string>
#include <vector>
#include <map>
