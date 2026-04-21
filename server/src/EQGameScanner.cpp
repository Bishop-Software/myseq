/* 
 * Smart EQ Offset Finder - GPL Edition
 * Copyright 2007-2009, Carpathian <Carpathian01@gmail.com>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */
#include "stdafx.h"
#include <fstream>
#include <vector>
#include <cstdint>
#include "EQGameScanner.h"
#include "minwindef.h"

typedef uint64_t *PQWORD;

/*
 * Offset Value Storage
 */
namespace EQPrimaryOffsets
{
QWORD Zone = 0x0;
QWORD ZoneInfo = 0x0;
QWORD SpawnHeader = 0x0;
QWORD CharInfo = 0x0;
QWORD Items = 0x0;
QWORD Target = 0x0;
QWORD World = 0x0;
}; // namespace EQPrimaryOffsets

namespace EQSpawnInfoOffsets
{
QWORD Next = 0x0;
QWORD Prev = 0x0;
QWORD Lastname = 0x0;
QWORD X = 0x0;
QWORD Y = 0x0;
QWORD Z = 0x0;
QWORD Speed = 0x0;
QWORD Heading = 0x0;
QWORD Name = 0x0;
QWORD Type = 0x0;
QWORD SpawnId = 0x0;
QWORD Hide = 0x0;
QWORD Level = 0x0;
QWORD Race = 0x0;
QWORD Class = 0x0;
}; // namespace EQSpawnInfoOffsets

EQGameScanner::EQGameScanner(void)
{
}

EQGameScanner::~EQGameScanner(void)
{
}
void EQGameScanner::setExe(TCHAR *str)
{
    executablePath = str;
}
bool EQGameScanner::executableExists() const
{
    std::ifstream file(executablePath.c_str(), std::ios::in);

    if (file)
    {
        file.close();
        return true;
    }

    return false;
}

DWORD EQGameScanner::findEQPointerOffset(DWORD startAddress, std::size_t blockSize, const PBYTE byteMask, const PCHAR charMask)
{
    std::ifstream file(executablePath.c_str(), std::ios::in | std::ios::binary);

    // If the file can't be opened, return 0 for pointer offset.
    if (!file)
        return 0;

    // Determine the byte-width of the target value encoded in the mask ('t' characters).
    const std::string maskStr(charMask);
    const std::size_t tFirst = maskStr.find_first_of("t");
    const std::size_t tLast  = maskStr.find_last_of("t");
    int typelen = (tFirst != std::string::npos && tLast != std::string::npos)
                      ? static_cast<int>(tLast - tFirst + 1)
                      : 4;
    if (typelen < 1)
        typelen = 4;

    // RAII buffer — no manual new[]/delete[].
    std::vector<uint8_t> buffer(blockSize, 0);

    // Move get pointer to the start of the block we want to search
    // then attempt to read blockSize bytes into the buffer.
    file.seekg(startAddress, std::ios::beg);
    file.read(reinterpret_cast<char *>(buffer.data()), static_cast<std::streamsize>(blockSize));

    // Helper lambda: read a value at a given index+offset in the buffer.
    const std::size_t tOffset = (tFirst != std::string::npos) ? tFirst : 0u;
    auto readValue = [&](std::size_t base) -> uint32_t {
        const uint8_t *p = buffer.data() + base + tOffset;
        if (typelen == 1)
            return static_cast<uint32_t>(*p);
        if (typelen == 2)
        {
            uint16_t w{};
            std::memcpy(&w, p, sizeof(w));
            return static_cast<uint32_t>(w);
        }
        uint32_t dw{};
        std::memcpy(&dw, p, sizeof(dw));
        return dw;
    };

    // Search for a position that fits our masks in memory.
    // Thanks to dom1n1k for the piece of code this is based off of.
    DWORD matchAddr = 0;
    for (DWORD i = 0; i < static_cast<DWORD>(blockSize); ++i)
    {
        if (compareData(buffer.data() + i, byteMask, charMask))
        {
            const uint32_t checkRet = readValue(i);
            if (checkRet < 536870912u)
            {
                matchAddr = i;
                break;
            }
        }
    }

    if (matchAddr == 0)
        return 0;

    return static_cast<DWORD>(readValue(matchAddr));
}

DWORD EQGameScanner::findEQStructureOffset(DWORD startAddress, std::size_t blockSize, const PBYTE byteMask, const PCHAR charMask, const QWORD baseEQPointerAddress)
{
    DWORD nRet = 0;

    const std::size_t maskLen = strlen(charMask);
    if (maskLen == 0)
        return nRet;

    // Create a new, editable, copy of byteMask.
    std::vector<uint8_t> newByteMask(byteMask, byteMask + maskLen);

    // Replace the EQPointer in our byteMask with the EQPointer given as an argument.
    // The location of the EQPointer is denoted by the letter o in our character mask.
    const std::size_t oPos = std::string(charMask).find_first_of("o");
    if (oPos != std::string::npos)
    {
        PQWORD valueToChange = reinterpret_cast<PQWORD>(newByteMask.data() + oPos);
        *valueToChange = baseEQPointerAddress;
    }

    // Use the updated byteMask to locate the EQStructureOffset
    nRet = findEQPointerOffset(startAddress, blockSize, newByteMask.data(), charMask);

    return nRet;
}

// Thanks to dom1n1k for the piece of code this is based off of.
bool EQGameScanner::compareData(const uint8_t *data, PBYTE byteMask, PCHAR charMask)
{
    for (; *charMask; ++charMask, ++data, ++byteMask)
    {
        if ((*charMask == 'x' || *charMask == 'o') && *data != *byteMask)
            return false;
    }
    return (*charMask) == '\0';
}

// ---------------------------------------------------------------------------
// Helper: run one primary (pointer) scan, append results to out.
// Returns true if the ini file was updated (reload needed).
// ---------------------------------------------------------------------------
bool EQGameScanner::runPrimaryScan(std::ostringstream &out,
                                   IniReaderInterface *ir_intf,
                                   NetworkServerInterface *net_intf,
                                   HWND hDlg,
                                   const PrimaryPatternEntry &entry,
                                   bool write_out,
                                   bool &reload)
{
    QWORD mystart   = (QWORD)ir_intf->readIntegerEntry(entry.iniSection, "Start", true);
    string mypattern = ir_intf->readEscapeStrings(entry.iniSection, "Pattern");
    string mymask    = ir_intf->readStringEntry(entry.iniSection, "Mask", true);

    DWORD matchAddr = findEQPointerOffset(static_cast<DWORD>(mystart), 0x100000,
                                          (PBYTE)mypattern.c_str(), (PCHAR)mymask.c_str());

    out << entry.outputLabel << "=0x" << std::hex << matchAddr;

    if (matchAddr != 0)
    {
        if (matchAddr == net_intf->current_offset(entry.offsetType))
        {
            out << " # Match\r\n";
        }
        else if (write_out)
        {
            std::string strout("0x");
            std::stringstream strm;
            strm << std::hex << matchAddr;
            strout.append(strm.str());
                if (ir_intf->writeStringEntry("Memory Offsets", entry.iniWriteKey, strout))
            {
                reload = true;
                out << " # Written to ini file\r\n";
            }
            else
            {
                out << " # Found - Write failed\r\n";
            }
        }
        else
        {
            out << " # Does not match ini file.\r\n";
            EnableWindow(GetDlgItem(hDlg, IDC_BUTTON2), TRUE);
        }
    }
    else
    {
        out << " #Not Found\r\n";
    }
    return reload;
}

bool EQGameScanner::ScanExecutable(HWND hDlg, IniReaderInterface *ir_intf, NetworkServerInterface *net_intf, bool write_out)
{
    if (!executableExists())
    {
        SetDlgItemText(hDlg, IDC_EDIT2, "Error: Could not locate the specified executable file.");
        return false;
    }
    bool reload = false;

    std::ostringstream findResults;
    std::ostringstream outputStream;

    WIN32_FILE_ATTRIBUTE_DATA FileData = {0};
    if (GetFileAttributesEx(executablePath.c_str(), GetFileExInfoStandard, &FileData))
    {
        TCHAR szFileDate[255];
        FILETIME ftLastMod = FileData.ftLastWriteTime;
        SYSTEMTIME st;
        FileTimeToSystemTime(&ftLastMod, &st);
        GetDateFormat(LOCALE_USER_DEFAULT, DATE_SHORTDATE, &st, nullptr, szFileDate, 255);
        if (write_out)
            ir_intf->writeStringEntry("File Info", "PatchDate", szFileDate);
        outputStream << "[File Info]\r\n";
        outputStream << "PatchDate=" << szFileDate << "\r\n\r\n";
        outputStream << "[Port]\r\n";
        UINT ini_port = (UINT)ir_intf->readIntegerEntry("Port", "Port");
        outputStream << "Port=" << ini_port << "\r\n\r\n";
    }

    outputStream << "[Memory Offsets]\r\n";

    // Table of all primary pointer scans
    static const PrimaryPatternEntry kPrimaryScans[] = {
        { "ZoneAddr",       "ZoneAddr",       "ZoneAddr",       (int)NetworkServer::OT_zonename  },
        { "SpawnHeaderAddr","SpawnHeaderAddr", "SpawnHeaderAddr",(int)NetworkServer::OT_spawnlist },
        { "CharInfo",       "CharInfo",        "CharInfo",       (int)NetworkServer::OT_self      },
        { "ItemsAddr",      "ItemsAddr",       "ItemsAddr",      (int)NetworkServer::OT_ground    },
        { "TargetAddr",     "TargetAddr",      "TargetAddr",     (int)NetworkServer::OT_target    },
        { "WorldAddr",      "WorldAddr",       "WorldAddr",      (int)NetworkServer::OT_world     },
    };

    for (const auto &entry : kPrimaryScans)
        runPrimaryScan(outputStream, ir_intf, net_intf, hDlg, entry, write_out, reload);

    std::string v = findResults.str() + outputStream.str();
    SetDlgItemText(hDlg, IDC_EDIT2, v.c_str());

    return reload;
}

// ---------------------------------------------------------------------------
// Helper: run one secondary (structure-offset) scan, append results to out.
// ---------------------------------------------------------------------------
void EQGameScanner::runSecondaryScan(std::ostringstream &out,
                                     IniReaderInterface *ir_intf,
                                     const SecondaryPatternEntry &entry,
                                     QWORD baseAddr)
{
    QWORD mystart    = (QWORD)ir_intf->readIntegerEntry(entry.iniSection, "Start", true);
    string mypattern = ir_intf->readEscapeStrings(entry.iniSection, "Pattern");
    string mymask    = ir_intf->readStringEntry(entry.iniSection, "Mask", true);

    QWORD matchAddr = findEQStructureOffset(static_cast<DWORD>(mystart), 0x100000,
                                            (PBYTE)mypattern.c_str(), (PCHAR)mymask.c_str(),
                                            baseAddr);

    out << entry.outputLabel << ":\r\n";
    out << "| Match Found @ " << ((matchAddr == 0) ? "FALSE" : "TRUE") << "\r\n";
    out << "| Offset -> 0x" << std::hex << matchAddr << "\r\n";
    out << "\r\n";
}

void EQGameScanner::ScanSecondary(HWND hDlg, IniReaderInterface *ir_intf, NetworkServerInterface *net_intf)
{
    if (!executableExists())
    {
        SetDlgItemText(hDlg, IDC_EDIT2, "Error: Could not locate the specified executable file.");
        return;
    }

    std::ostringstream findResults;
    std::ostringstream outputStream;

    WIN32_FILE_ATTRIBUTE_DATA FileData = {0};
    if (GetFileAttributesEx(executablePath.c_str(), GetFileExInfoStandard, &FileData))
    {
        TCHAR szFileDate[255];
        FILETIME ftLastMod = FileData.ftLastWriteTime;
        SYSTEMTIME st;
        FileTimeToSystemTime(&ftLastMod, &st);
        GetDateFormat(LOCALE_USER_DEFAULT, DATE_SHORTDATE, &st, nullptr, szFileDate, 255);
        string::size_type index = executablePath.find_last_of("\\/");
        string myfilename = executablePath.substr(index + 1, executablePath.size()).c_str();
        findResults << myfilename.c_str() << " Modified=" << szFileDate << "\r\n";
    }

    // Resolve base CharInfo address: prefer live pattern scan, fall back to ini.
    QWORD charInfoBase;
    {
        QWORD mystart    = (QWORD)ir_intf->readIntegerEntry("CharInfo", "Start", true);
        string mypattern = ir_intf->readEscapeStrings("CharInfo", "Pattern");
        string mymask    = ir_intf->readStringEntry("CharInfo", "Mask", true);
        DWORD scanned    = findEQPointerOffset(static_cast<DWORD>(mystart), 0x100000,
                                               (PBYTE)mypattern.c_str(), (PCHAR)mymask.c_str());
        charInfoBase = (scanned != 0) ? scanned : net_intf->current_offset((int)NetworkServer::OT_self);
    }
    EQPrimaryOffsets::CharInfo = charInfoBase;

    outputStream << "SpawnInfo Offsets\r\n";

    // Table of all secondary structure-offset scans
    static const SecondaryPatternEntry kSecondaryScans[] = {
        { "SpawnInfoNextOffset",     "NextOffset"    },
        { "SpawnInfoPrevOffset",     "PrevOffset"    },
        { "SpawnInfoLastnameOffset", "LastnameOffset"},
        { "SpawnInfoXOffset",        "XOffset"       },
        { "SpawnInfoYOffset",        "YOffset"       },
        { "SpawnInfoZOffset",        "ZOffset"       },
        { "SpawnInfoSpeedOffset",    "SpeedOffset"   },
        { "SpawnInfoHeadingOffset",  "HeadingOffset" },
        { "SpawnInfoNameOffset",     "NameOffset"    },
        { "SpawnInfoTypeOffset",     "TypeOffset"    },
        { "SpawnInfoSpawnIDOffset",  "SpawnIDOffset" },
        { "SpawnInfoOwnerIDOffset",  "OwnerIDOffset" },
        { "SpawnInfoHideOffset",     "HideOffset"    },
        { "SpawnInfoLevelOffset",    "LevelOffset"   },
        { "SpawnInfoRaceOffset",     "RaceOffset"    },
        { "SpawnInfoClassOffset",    "ClassOffset"   },
        { "SpawnInfoPrimaryOffset",  "PrimaryOffset" },
        { "SpawnInfoOffhandOffset",  "OffhandOffset" },
    };

    for (const auto &entry : kSecondaryScans)
        runSecondaryScan(outputStream, ir_intf, entry, charInfoBase);

    findResults << "\r\n";
    std::string v = findResults.str() + outputStream.str();
    SetDlgItemText(hDlg, IDC_EDIT2, v.c_str());
}

