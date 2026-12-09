/**
 * @file ISheetReader.h
 * @brief Abstract sheet reader interface for Excel and CSV backends.
 */
#ifndef UDPPACKETSIM_ISHEETREADER_H
#define UDPPACKETSIM_ISHEETREADER_H

#include <string>
#include <vector>

typedef std::vector<std::string> SheetRow;
typedef std::vector<SheetRow> SheetGrid;

/**
 * @class ISheetReader
 * @brief Reads named worksheets as string grids (header-aware callers).
 *
 * Implementations must not throw across the UI/worker boundary; return codes
 * and @p errMsg convey failures.
 */
class ISheetReader
{
public:
    virtual ~ISheetReader() {}

    /**
     * Open @p path (xlsx or CSV base path depending on implementation).
     * @return 0 on success.
     */
    virtual int Open(const std::string& path, std::string& errMsg) = 0;

    /** Close any open workbook / handles. Safe to call multiple times. */
    virtual void Close() = 0;

    /**
     * Read a sheet by name (case-insensitive) into @p out as UsedRange values.
     * Empty cells become empty strings. Numbers are converted to decimal text.
     * @return 0 on success.
     */
    virtual int ReadSheet(const std::string& sheetName,
                          SheetGrid& out,
                          std::string& errMsg) = 0;
};

#endif /* UDPPACKETSIM_ISHEETREADER_H */
