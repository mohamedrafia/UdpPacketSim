/**
 * @file ExcelReader.cpp
 * @brief Excel.Application late-binding implementation.
 */
#include "ExcelReader.h"

#ifdef _WIN32

#include <windows.h>
#include <ole2.h>
#include <oleauto.h>
#include <sstream>
#include <cstdio>
#include <cstring>
#include <string>

#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "oleaut32.lib")

namespace
{
void VariantClearSafe(VARIANT& v)
{
    VariantClear(&v);
}
} /* anonymous */

CExcelSheetReader::CExcelSheetReader()
    : m_comInit(false)
    , m_open(false)
    , m_app(0)
    , m_workbook(0)
{
}

CExcelSheetReader::~CExcelSheetReader()
{
    Close();
}

void CExcelSheetReader::ReleaseDispatch(IDispatch*& p)
{
    if (p)
    {
        p->Release();
        p = 0;
    }
}

std::string CExcelSheetReader::BstrToUtf8(BSTR b)
{
    if (!b)
        return std::string();
    int len = WideCharToMultiByte(CP_UTF8, 0, b, -1, 0, 0, 0, 0);
    if (len <= 1)
        return std::string();
    std::string s;
    s.resize(static_cast<std::size_t>(len - 1));
    WideCharToMultiByte(CP_UTF8, 0, b, -1, &s[0], len, 0, 0);
    return s;
}

std::string CExcelSheetReader::VariantToString(const VARIANT& v)
{
    if (v.vt == VT_EMPTY || v.vt == VT_NULL || v.vt == VT_ERROR)
        return std::string();

    if (v.vt == (VT_BYREF | VT_VARIANT) && v.pvarVal)
        return VariantToString(*v.pvarVal);

    VARIANT tmp;
    VariantInit(&tmp);
    if (SUCCEEDED(VariantChangeType(&tmp, const_cast<VARIANT*>(&v), 0, VT_BSTR)))
    {
        std::string s = BstrToUtf8(tmp.bstrVal);
        VariantClear(&tmp);
        return s;
    }

    /* Fallback for numbers already as R8/I4 */
    if (v.vt == VT_R8)
    {
        char buf[64];
        double d = v.dblVal;
        if (d == static_cast<double>(static_cast<long>(d)))
            std::sprintf(buf, "%ld", static_cast<long>(d));
        else
            std::sprintf(buf, "%.15g", d);
        return std::string(buf);
    }
    if (v.vt == VT_I4)
    {
        char buf[32];
        std::sprintf(buf, "%ld", v.lVal);
        return std::string(buf);
    }
    return std::string();
}

int CExcelSheetReader::InvokeMethod(IDispatch* obj, const wchar_t* name, DISPPARAMS* params,
                                    VARIANT* result, WORD flags, std::string& errMsg)
{
    if (!obj)
    {
        errMsg = "Null IDispatch.";
        return 1;
    }

    DISPID dispid = 0;
    OLECHAR* n = const_cast<OLECHAR*>(name);
    HRESULT hr = obj->GetIDsOfNames(IID_NULL, &n, 1, LOCALE_USER_DEFAULT, &dispid);
    if (FAILED(hr))
    {
        errMsg = "GetIDsOfNames failed.";
        return 2;
    }

    EXCEPINFO excep;
    memset(&excep, 0, sizeof(excep));
    UINT argErr = 0;
    hr = obj->Invoke(dispid, IID_NULL, LOCALE_USER_DEFAULT, flags, params, result, &excep, &argErr);
    if (FAILED(hr))
    {
        if (excep.bstrDescription)
            errMsg = BstrToUtf8(excep.bstrDescription);
        else
            errMsg = "IDispatch::Invoke failed.";
        SysFreeString(excep.bstrSource);
        SysFreeString(excep.bstrDescription);
        SysFreeString(excep.bstrHelpFile);
        return 3;
    }
    return 0;
}

int CExcelSheetReader::GetProperty(IDispatch* obj, const wchar_t* name, VARIANT* result, std::string& errMsg)
{
    DISPPARAMS dp = { 0, 0, 0, 0 };
    return InvokeMethod(obj, name, &dp, result, DISPATCH_PROPERTYGET, errMsg);
}

int CExcelSheetReader::PutProperty(IDispatch* obj, const wchar_t* name, VARIANT* value, std::string& errMsg)
{
    DISPID named = DISPID_PROPERTYPUT;
    DISPPARAMS dp;
    dp.cArgs = 1;
    dp.cNamedArgs = 1;
    dp.rgvarg = value;
    dp.rgdispidNamedArgs = &named;
    return InvokeMethod(obj, name, &dp, 0, DISPATCH_PROPERTYPUT, errMsg);
}

int CExcelSheetReader::CallMethod0(IDispatch* obj, const wchar_t* name, VARIANT* result, std::string& errMsg)
{
    DISPPARAMS dp = { 0, 0, 0, 0 };
    return InvokeMethod(obj, name, &dp, result, DISPATCH_METHOD, errMsg);
}

int CExcelSheetReader::CallMethod1(IDispatch* obj, const wchar_t* name, VARIANT* arg0,
                                   VARIANT* result, std::string& errMsg)
{
    DISPPARAMS dp;
    dp.cArgs = 1;
    dp.cNamedArgs = 0;
    dp.rgvarg = arg0;
    dp.rgdispidNamedArgs = 0;
    return InvokeMethod(obj, name, &dp, result, DISPATCH_METHOD, errMsg);
}

int CExcelSheetReader::CreateExcelApp(std::string& errMsg)
{
    CLSID clsid;
    HRESULT hr = CLSIDFromProgID(L"Excel.Application", &clsid);
    if (FAILED(hr))
    {
        errMsg = "Excel.Application ProgID not registered (is Excel installed?).";
        return 1;
    }

    IUnknown* unk = 0;
    hr = CoCreateInstance(clsid, 0, CLSCTX_LOCAL_SERVER, IID_IUnknown, reinterpret_cast<void**>(&unk));
    if (FAILED(hr) || !unk)
    {
        errMsg = "CoCreateInstance(Excel.Application) failed.";
        return 2;
    }

    hr = unk->QueryInterface(IID_IDispatch, reinterpret_cast<void**>(&m_app));
    unk->Release();
    if (FAILED(hr) || !m_app)
    {
        errMsg = "QueryInterface(IDispatch) on Excel failed.";
        m_app = 0;
        return 3;
    }

    /* Visible = false */
    VARIANT vFalse;
    VariantInit(&vFalse);
    vFalse.vt = VT_BOOL;
    vFalse.boolVal = VARIANT_FALSE;
    PutProperty(m_app, L"Visible", &vFalse, errMsg);
    PutProperty(m_app, L"DisplayAlerts", &vFalse, errMsg);
    VariantClear(&vFalse);
    return 0;
}

int CExcelSheetReader::Open(const std::string& path, std::string& errMsg)
{
    Close();

    HRESULT hr = CoInitialize(0);
    if (hr == S_OK)
        m_comInit = true;
    else if (hr == S_FALSE)
        m_comInit = true; /* already initialized; still balance with Uninitialize carefully */
    else if (hr == RPC_E_CHANGED_MODE)
    {
        /* COM already in different mode; continue without our Uninitialize */
        m_comInit = false;
    }
    else
    {
        errMsg = "CoInitialize failed.";
        return 1;
    }

    if (CreateExcelApp(errMsg) != 0)
    {
        if (m_comInit)
        {
            CoUninitialize();
            m_comInit = false;
        }
        return 2;
    }

    /* Workbooks */
    VARIANT vWorkbooks;
    VariantInit(&vWorkbooks);
    if (GetProperty(m_app, L"Workbooks", &vWorkbooks, errMsg) != 0 || vWorkbooks.vt != VT_DISPATCH)
    {
        VariantClearSafe(vWorkbooks);
        Close();
        errMsg = "Cannot get Excel.Workbooks.";
        return 3;
    }
    IDispatch* workbooks = vWorkbooks.pdispVal;

    /* Open(Filename, ReadOnly=true) — pack args in reverse order for DISPPARAMS */
    int wideLen = MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, 0, 0);
    std::wstring wpath;
    wpath.resize(wideLen > 0 ? static_cast<std::size_t>(wideLen - 1) : 0);
    if (wideLen > 1)
        MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, &wpath[0], wideLen);

    VARIANT args[2];
    VariantInit(&args[0]);
    VariantInit(&args[1]);
    /* rgvarg[0] = last param = ReadOnly */
    args[0].vt = VT_BOOL;
    args[0].boolVal = VARIANT_TRUE;
    args[1].vt = VT_BSTR;
    args[1].bstrVal = SysAllocString(wpath.c_str());

    DISPPARAMS dp;
    dp.cArgs = 2;
    dp.cNamedArgs = 0;
    dp.rgvarg = args;
    dp.rgdispidNamedArgs = 0;

    VARIANT vBook;
    VariantInit(&vBook);
    int rc = InvokeMethod(workbooks, L"Open", &dp, &vBook, DISPATCH_METHOD, errMsg);
    SysFreeString(args[1].bstrVal);
    VariantClearSafe(vWorkbooks);

    if (rc != 0 || vBook.vt != VT_DISPATCH || !vBook.pdispVal)
    {
        VariantClearSafe(vBook);
        Close();
        if (errMsg.empty())
            errMsg = "Workbooks.Open failed.";
        return 4;
    }

    m_workbook = vBook.pdispVal; /* take ownership; do not VariantClear */
    m_open = true;
    errMsg.clear();
    return 0;
}

void CExcelSheetReader::Close()
{
    std::string ignore;

    if (m_workbook)
    {
        /* Close(false) — don't save */
        VARIANT vFalse;
        VariantInit(&vFalse);
        vFalse.vt = VT_BOOL;
        vFalse.boolVal = VARIANT_FALSE;
        CallMethod1(m_workbook, L"Close", &vFalse, 0, ignore);
        VariantClear(&vFalse);
        ReleaseDispatch(m_workbook);
    }

    if (m_app)
    {
        CallMethod0(m_app, L"Quit", 0, ignore);
        ReleaseDispatch(m_app);
    }

    if (m_comInit)
    {
        CoUninitialize();
        m_comInit = false;
    }
    m_open = false;
}

int CExcelSheetReader::ReadUsedRange(IDispatch* worksheet, SheetGrid& out, std::string& errMsg)
{
    out.clear();
    VARIANT vUsed;
    VariantInit(&vUsed);
    if (GetProperty(worksheet, L"UsedRange", &vUsed, errMsg) != 0 || vUsed.vt != VT_DISPATCH)
    {
        VariantClearSafe(vUsed);
        errMsg = "Cannot get UsedRange.";
        return 1;
    }
    IDispatch* used = vUsed.pdispVal;

    VARIANT vValue;
    VariantInit(&vValue);
    if (GetProperty(used, L"Value2", &vValue, errMsg) != 0)
    {
        VariantClearSafe(vUsed);
        return 2;
    }

    /* Value2 may be a single cell (scalar) or a SAFEARRAY of VARIANT (2D). */
    if (vValue.vt == (VT_ARRAY | VT_VARIANT))
    {
        SAFEARRAY* sa = vValue.parray;
        LONG l1 = 0, u1 = 0, l2 = 0, u2 = 0;
        SafeArrayGetLBound(sa, 1, &l1);
        SafeArrayGetUBound(sa, 1, &u1);
        SafeArrayGetLBound(sa, 2, &l2);
        SafeArrayGetUBound(sa, 2, &u2);

        for (LONG r = l1; r <= u1; ++r)
        {
            SheetRow row;
            for (LONG c = l2; c <= u2; ++c)
            {
                LONG idx[2];
                idx[0] = r;
                idx[1] = c;
                VARIANT cell;
                VariantInit(&cell);
                if (SUCCEEDED(SafeArrayGetElement(sa, idx, &cell)))
                {
                    row.push_back(VariantToString(cell));
                    VariantClear(&cell);
                }
                else
                    row.push_back(std::string());
            }
            out.push_back(row);
        }
    }
    else
    {
        /* Single cell */
        SheetRow row;
        row.push_back(VariantToString(vValue));
        out.push_back(row);
    }

    VariantClearSafe(vValue);
    VariantClearSafe(vUsed);
    errMsg.clear();
    return 0;
}

int CExcelSheetReader::ReadSheet(const std::string& sheetName, SheetGrid& out, std::string& errMsg)
{
    out.clear();
    if (!m_open || !m_workbook)
    {
        errMsg = "Excel workbook is not open.";
        return 1;
    }

    VARIANT vSheets;
    VariantInit(&vSheets);
    if (GetProperty(m_workbook, L"Worksheets", &vSheets, errMsg) != 0 || vSheets.vt != VT_DISPATCH)
    {
        VariantClearSafe(vSheets);
        errMsg = "Cannot get Worksheets.";
        return 2;
    }

    int wideLen = MultiByteToWideChar(CP_UTF8, 0, sheetName.c_str(), -1, 0, 0);
    std::wstring wname;
    wname.resize(wideLen > 0 ? static_cast<std::size_t>(wideLen - 1) : 0);
    if (wideLen > 1)
        MultiByteToWideChar(CP_UTF8, 0, sheetName.c_str(), -1, &wname[0], wideLen);

    VARIANT vName;
    VariantInit(&vName);
    vName.vt = VT_BSTR;
    vName.bstrVal = SysAllocString(wname.c_str());

    /* Worksheets.Item(name) — Item is the default property; try Item */
    VARIANT vSheet;
    VariantInit(&vSheet);
    int rc = CallMethod1(vSheets.pdispVal, L"Item", &vName, &vSheet, errMsg);
    SysFreeString(vName.bstrVal);
    VariantClearSafe(vSheets);

    if (rc != 0 || vSheet.vt != VT_DISPATCH || !vSheet.pdispVal)
    {
        VariantClearSafe(vSheet);
        errMsg = "Worksheet not found: " + sheetName;
        return 3;
    }

    rc = ReadUsedRange(vSheet.pdispVal, out, errMsg);
    VariantClearSafe(vSheet);
    return rc;
}

#endif /* _WIN32 */
