/**
 * @file CsvReader.cpp
 * @brief CSV sheet reader implementation.
 */
#include "CsvReader.h"
#include "PacketConfig.h"
#include <fstream>
#include <cctype>

CCsvSheetReader::CCsvSheetReader()
    : m_open(false)
{
}

CCsvSheetReader::~CCsvSheetReader()
{
    Close();
}

std::string CCsvSheetReader::DirName(const std::string& path)
{
    std::size_t p = path.find_last_of("/\\");
    if (p == std::string::npos)
        return std::string(".");
    if (p == 0)
        return path.substr(0, 1);
    return path.substr(0, p);
}

std::string CCsvSheetReader::BaseNameNoExt(const std::string& path)
{
    std::size_t p = path.find_last_of("/\\");
    std::string name = (p == std::string::npos) ? path : path.substr(p + 1);
    std::size_t dot = name.find_last_of('.');
    if (dot != std::string::npos)
        name = name.substr(0, dot);
    return name;
}

bool CCsvSheetReader::FileExists(const std::string& path)
{
    std::ifstream f(path.c_str());
    return f.good();
}

int CCsvSheetReader::Open(const std::string& path, std::string& errMsg)
{
    Close();
    m_baseDir = DirName(path);
    m_baseName = BaseNameNoExt(path);
    if (m_baseName.empty())
        m_baseName = "PacketConfig";

    /* Prefer PacketConfig_Network.csv next to the chosen file. */
    const char* sheets[] = { "Network", "PacketConfig", "DataMap" };
    for (int i = 0; i < 3; ++i)
    {
        std::string candidate = m_baseDir + "/" + m_baseName + "_" + sheets[i] + ".csv";
        if (!FileExists(candidate))
        {
            /* Also try PacketConfig_<Sheet>.csv when user picked a different name */
            candidate = m_baseDir + "/PacketConfig_" + sheets[i] + ".csv";
        }
        if (!FileExists(candidate))
        {
            errMsg = "CSV file not found for sheet " + std::string(sheets[i]) +
                     " (expected " + m_baseDir + "/" + m_baseName + "_" + sheets[i] + ".csv)";
            return 1;
        }
        std::string key = sheets[i];
        for (std::size_t k = 0; k < key.size(); ++k)
            key[k] = static_cast<char>(std::tolower(static_cast<unsigned char>(key[k])));
        m_sheetFiles[key] = candidate;
    }

    m_open = true;
    errMsg.clear();
    return 0;
}

void CCsvSheetReader::Close()
{
    m_sheetFiles.clear();
    m_open = false;
}

int CCsvSheetReader::ReadSheet(const std::string& sheetName, SheetGrid& out, std::string& errMsg)
{
    out.clear();
    if (!m_open)
    {
        errMsg = "CSV reader is not open.";
        return 1;
    }

    std::string key = sheetName;
    for (std::size_t i = 0; i < key.size(); ++i)
        key[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(key[i])));

    std::map<std::string, std::string>::const_iterator it = m_sheetFiles.find(key);
    if (it == m_sheetFiles.end())
    {
        errMsg = "Unknown sheet name: " + sheetName;
        return 2;
    }
    return ParseFile(it->second, out, errMsg);
}

int CCsvSheetReader::ParseFile(const std::string& filePath, SheetGrid& out, std::string& errMsg)
{
    out.clear();
    std::ifstream in(filePath.c_str());
    if (!in)
    {
        errMsg = "Cannot open CSV: " + filePath;
        return 1;
    }

    std::string line;
    while (std::getline(in, line))
    {
        /* Strip CR from CRLF */
        if (!line.empty() && line[line.size() - 1] == '\r')
            line.erase(line.size() - 1);

        SheetRow row;
        std::string cell;
        bool inQuotes = false;
        for (std::size_t i = 0; i < line.size(); ++i)
        {
            char ch = line[i];
            if (inQuotes)
            {
                if (ch == '"')
                {
                    if (i + 1 < line.size() && line[i + 1] == '"')
                    {
                        cell.push_back('"');
                        ++i;
                    }
                    else
                        inQuotes = false;
                }
                else
                    cell.push_back(ch);
            }
            else
            {
                if (ch == '"')
                    inQuotes = true;
                else if (ch == ',')
                {
                    row.push_back(cell);
                    cell.clear();
                }
                else
                    cell.push_back(ch);
            }
        }
        row.push_back(cell);

        /* Skip fully empty lines */
        bool any = false;
        for (std::size_t c = 0; c < row.size(); ++c)
        {
            if (!CPacketConfigLoader::Trim(row[c]).empty())
            {
                any = true;
                break;
            }
        }
        if (any)
            out.push_back(row);
    }

    if (out.empty())
    {
        errMsg = "CSV is empty: " + filePath;
        return 2;
    }
    errMsg.clear();
    return 0;
}
