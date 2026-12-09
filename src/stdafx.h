/**
 * @file stdafx.h
 * @brief Precompiled header for the MFC dialog application.
 */
#pragma once

#ifndef VC_EXTRALEAN
#define VC_EXTRALEAN
#endif

#include "targetver.h"

#define _ATL_CSTRING_EXPLICIT_CONSTRUCTORS

/* Winsock2 before windows.h (pulled in by afxwin.h) */
#ifndef _WINSOCKAPI_
#include <winsock2.h>
#include <ws2tcpip.h>
#endif

#include <afxwin.h>
#include <afxext.h>
#include <afxdisp.h>
#include <afxdtctl.h>
#ifndef _AFX_NO_AFXCMN_SUPPORT
#include <afxcmn.h>
#endif

#include <string>
#include <vector>
#include <map>
