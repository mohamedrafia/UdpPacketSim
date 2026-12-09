/**
 * @file CsvReader.h
 * @brief CSV fallback sheet reader (no Excel required).
 */
#ifndef UDPPACKETSIM_CSVREADER_H
#define UDPPACKETSIM_CSVREADER_H

#include "ISheetReader.h"
#include <map>

/**
 * @class CCsvSheetReader
 * @brief Loads PacketConfig_Network.csv / _PacketConfig.csv / _DataMap.csv.
 *
 * Open() accepts either a .xlsx path (sibling CSVs are derived) or a directory /
 * base path. Sheet names "Network", "PacketConfig", "DataMap" map to those files.
 */
class CCsvSheetReader : public ISheetReader
{
public:
    CCsvSheetReader();
    virtual ~CCsvSheetReader();

    virtual int Open(const std::string& path, std::string& errMsg);
    virtual void Close();
    virtual int ReadSheet(const std::string& sheetName, SheetGrid& out, std::string& errMsg);

    /** Parse a single CSV file into a grid. */
    static int ParseFile(const std::string& filePath, SheetGrid& out, std::string& errMsg);

private:
    std::string m_baseDir;
    std::string m_baseName; /**< e.g. "PacketConfig" */
    std::map<std::string, std::string> m_sheetFiles; /**< lower(sheet) -> path */
    bool m_open;

    static std::string DirName(const std::string& path);
    static std::string BaseNameNoExt(const std::string& path);
    static bool FileExists(const std::string& path);
};

#endif /* UDPPACKETSIM_CSVREADER_H */
