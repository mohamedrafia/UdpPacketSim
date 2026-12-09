/**
 * @file ExcelReader.h
 * @brief Excel COM late-binding sheet reader (no Office type-library imports).
 */
#ifndef UDPPACKETSIM_EXCELREADER_H
#define UDPPACKETSIM_EXCELREADER_H

#include "ISheetReader.h"

#ifdef _WIN32

/* Do not include <windows.h> before MFC in MFC TUs — use PCH / afx headers. */
#ifndef __AFX_H__
#include <windows.h>
#endif
#include <oleauto.h>

/**
 * @class CExcelSheetReader
 * @brief Reads worksheets via Excel.Application IDispatch automation.
 *
 * Always CoInitialize / CoUninitialize and Quit Excel on all paths.
 * Uses COleDispatchDriver-style Invoke helpers without importing Excel TLB.
 */
class CExcelSheetReader : public ISheetReader
{
public:
    CExcelSheetReader();
    virtual ~CExcelSheetReader();

    virtual int Open(const std::string& path, std::string& errMsg);
    virtual void Close();
    virtual int ReadSheet(const std::string& sheetName, SheetGrid& out, std::string& errMsg);

private:
    bool m_comInit;
    bool m_open;
    IDispatch* m_app;      /**< Excel.Application */
    IDispatch* m_workbook; /**< Workbook */

    void ReleaseDispatch(IDispatch*& p);
    int CreateExcelApp(std::string& errMsg);
    int InvokeMethod(IDispatch* obj, const wchar_t* name, DISPPARAMS* params,
                     VARIANT* result, WORD flags, std::string& errMsg);
    int GetProperty(IDispatch* obj, const wchar_t* name, VARIANT* result, std::string& errMsg);
    int PutProperty(IDispatch* obj, const wchar_t* name, VARIANT* value, std::string& errMsg);
    int CallMethod0(IDispatch* obj, const wchar_t* name, VARIANT* result, std::string& errMsg);
    int CallMethod1(IDispatch* obj, const wchar_t* name, VARIANT* arg0,
                    VARIANT* result, std::string& errMsg);

    static std::string BstrToUtf8(BSTR b);
    static std::string VariantToString(const VARIANT& v);
    int ReadUsedRange(IDispatch* worksheet, SheetGrid& out, std::string& errMsg);
};

#else /* !_WIN32 */

/** Stub for non-Windows hosts (unit-test / documentation builds). */
class CExcelSheetReader : public ISheetReader
{
public:
    virtual int Open(const std::string& /*path*/, std::string& errMsg)
    {
        errMsg = "Excel COM is only available on Windows.";
        return 1;
    }
    virtual void Close() {}
    virtual int ReadSheet(const std::string& /*sheetName*/, SheetGrid& /*out*/, std::string& errMsg)
    {
        errMsg = "Excel COM is only available on Windows.";
        return 1;
    }
};

#endif /* _WIN32 */

#endif /* UDPPACKETSIM_EXCELREADER_H */
