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

using namespace std;
#include <fstream>
#include <vector>
#include <cstdint>
#include "EQGameScanner.h"
#include "minwindef.h"

typedef uint64_t *PQWORD;

namespace
{
// Temporary diagnostics switch for scanner investigations.
static const bool kEnableScannerDebugDump = true;

// Temporary widened scan window for pattern-troubleshooting runs.
static const std::size_t kScannerDebugScanWindow = 0x300000;

struct PointerScanDebugInfo
{
    QWORD startAddress = 0;
    std::size_t maskLen = 0;
    std::size_t patternBytes = 0;
    std::size_t bytesRead = 0;
    bool ripMode = false;
    bool hasFirstMatchCandidate = false;
    std::size_t firstMatchCandidateIndex = 0;
};

static PointerScanDebugInfo g_lastPointerScanDebugInfo;

static void appendScannerDebugLine(std::ostringstream &out)
{
    if (!kEnableScannerDebugDump)
        return;

    out << "  | DBG Start=0x" << std::hex << g_lastPointerScanDebugInfo.startAddress
        << " Mode=" << (g_lastPointerScanDebugInfo.ripMode ? "RIP" : "ABS")
        << " MaskLen=" << std::dec << g_lastPointerScanDebugInfo.maskLen
        << " PatternBytes=" << g_lastPointerScanDebugInfo.patternBytes
        << " BytesRead=" << g_lastPointerScanDebugInfo.bytesRead
        << " FirstCandidate=";

    if (g_lastPointerScanDebugInfo.hasFirstMatchCandidate)
        out << "0x" << std::hex << g_lastPointerScanDebugInfo.firstMatchCandidateIndex;
    else
        out << "NONE";

    out << "\r\n";
}

/// Convert a raw file byte offset into a virtual address using the loaded
/// section table. Returns 0 if the offset does not fall within any section.
static QWORD fileOffsetToVA(QWORD fileOffset, const PEImageInfo &info)
{
    for (const auto &section : info.sections)
    {
        if (section.pointerToRawData == 0 || section.sizeOfRawData == 0)
            continue;
        if (fileOffset >= section.pointerToRawData &&
            fileOffset <  section.pointerToRawData + section.sizeOfRawData)
        {
            return info.imageBase
                   + section.virtualAddress
                   + (fileOffset - section.pointerToRawData);
        }
    }
    return 0;
}

} // namespace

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

EQGameScanner::EQGameScanner()
= default;

EQGameScanner::~EQGameScanner()
= default;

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

bool EQGameScanner::parsePEHeaders(PEImageInfo &out) const
{
    out = PEImageInfo{};

    std::ifstream file(executablePath.c_str(), std::ios::in | std::ios::binary);
    if (!file)
        return false;

    // DOS header — verify MZ signature and find the PE header offset.
    IMAGE_DOS_HEADER dosHeader{};
    file.read(reinterpret_cast<char *>(&dosHeader), sizeof(dosHeader));
    if (static_cast<std::size_t>(file.gcount()) != sizeof(dosHeader))
        return false;
    if (dosHeader.e_magic != IMAGE_DOS_SIGNATURE)
        return false;

    // PE signature ("PE\0\0").
    file.seekg(dosHeader.e_lfanew, std::ios::beg);
    DWORD peSignature = 0;
    file.read(reinterpret_cast<char *>(&peSignature), sizeof(peSignature));
    if (static_cast<std::size_t>(file.gcount()) != sizeof(peSignature))
        return false;
    if (peSignature != IMAGE_NT_SIGNATURE)
        return false;

    // File header — number of sections and optional header size.
    IMAGE_FILE_HEADER fileHeader{};
    file.read(reinterpret_cast<char *>(&fileHeader), sizeof(fileHeader));
    if (static_cast<std::size_t>(file.gcount()) != sizeof(fileHeader))
        return false;

    // Optional header — 64-bit only.
    IMAGE_OPTIONAL_HEADER64 optHeader{};
    file.read(reinterpret_cast<char *>(&optHeader), sizeof(optHeader));
    if (static_cast<std::size_t>(file.gcount()) != sizeof(optHeader))
        return false;
    if (optHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC)
        return false;

    out.imageBase = static_cast<QWORD>(optHeader.ImageBase);

    // Section headers follow at a fixed offset from the PE signature.
    const DWORD sectionTableOffset = dosHeader.e_lfanew
                                   + sizeof(DWORD)              // PE signature
                                   + sizeof(IMAGE_FILE_HEADER)
                                   + fileHeader.SizeOfOptionalHeader;
    file.seekg(sectionTableOffset, std::ios::beg);

    out.sections.reserve(fileHeader.NumberOfSections);
    for (WORD i = 0; i < fileHeader.NumberOfSections; ++i)
    {
        IMAGE_SECTION_HEADER sh{};
        file.read(reinterpret_cast<char *>(&sh), sizeof(sh));
        if (static_cast<std::size_t>(file.gcount()) != sizeof(sh))
            break;

        PESectionInfo info{};
        std::memcpy(info.name, sh.Name, IMAGE_SIZEOF_SHORT_NAME);
        info.name[IMAGE_SIZEOF_SHORT_NAME] = '\0';
        info.virtualAddress   = sh.VirtualAddress;
        info.pointerToRawData = sh.PointerToRawData;
        info.sizeOfRawData    = sh.SizeOfRawData;
        out.sections.push_back(info);
    }

    out.valid = true;
    return true;
}

QWORD EQGameScanner::findEQPointerOffset(QWORD startAddress, std::size_t blockSize, const PBYTE byteMask, const PCHAR charMask)
{
    std::ifstream file(executablePath.c_str(), std::ios::in | std::ios::binary);

    // If the file can't be opened, return 0 for pointer offset.
    if (!file)
        return 0;

    const std::string maskStr(charMask);
    if (maskStr.empty() || blockSize == 0)
        return 0;

    // 'r' anywhere in the mask enables RIP-relative resolution using the extracted 't' field.
    const bool ripRelative = (maskStr.find('r') != std::string::npos);

    // Parse PE headers now so the RIP resolver has section VA mapping available.
    // Only required for RIP mode, but parsing upfront avoids a second file open later.
    PEImageInfo peInfo;
    if (ripRelative && !parsePEHeaders(peInfo))
        return 0;

    // Initialize per-scan diagnostics.
    const std::size_t preservedPatternBytes = g_lastPointerScanDebugInfo.patternBytes;
    g_lastPointerScanDebugInfo = PointerScanDebugInfo{};
    g_lastPointerScanDebugInfo.patternBytes = preservedPatternBytes;
    g_lastPointerScanDebugInfo.startAddress = startAddress;
    g_lastPointerScanDebugInfo.ripMode = ripRelative;
    g_lastPointerScanDebugInfo.maskLen = maskStr.length();

    // Determine the byte-width of the target value encoded in the mask ('t' characters).
    const std::size_t tFirst = maskStr.find('t');
    const std::size_t tLast = maskStr.find_last_of('t');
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

    const std::size_t bytesRead = static_cast<std::size_t>(file.gcount());
    g_lastPointerScanDebugInfo.bytesRead = bytesRead;
    const std::size_t maskLen = maskStr.length();
    if (bytesRead < maskLen)
        return 0;

    // Helper lambda: read the extracted 't' value at a given index+offset.
    const std::size_t tOffset = (tFirst != std::string::npos) ? tFirst : 0u;
    auto readExtractedValue = [&](std::size_t base) -> uint32_t {
        const std::size_t valueSize = (typelen == 1) ? sizeof(uint8_t) : ((typelen == 2) ? sizeof(uint16_t) : sizeof(uint32_t));
        if (base + tOffset + valueSize > bytesRead)
            return 0xFFFFFFFFu;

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
    bool found = false;
    QWORD matchAddr = 0;
    for (std::size_t i = 0; i + maskLen <= bytesRead; ++i)
    {
        if (compareData(buffer.data() + i, byteMask, charMask))
        {
            if (!g_lastPointerScanDebugInfo.hasFirstMatchCandidate)
            {
                g_lastPointerScanDebugInfo.hasFirstMatchCandidate = true;
                g_lastPointerScanDebugInfo.firstMatchCandidateIndex = i;
            }

            const uint32_t checkRet = readExtractedValue(i);
            if (ripRelative)
            {
                // For RIP-relative signatures, accept the first candidate and resolve after the loop.
                found = true;
                matchAddr = static_cast<QWORD>(i);
                break;
            }

            if (checkRet < 536870912u)
            {
                found = true;
                matchAddr = static_cast<QWORD>(i);
                break;
            }
        }
    }

    if (!found)
        return 0;

    const uint32_t extracted = readExtractedValue(matchAddr);

    if (ripRelative)
    {
        // RIP-relative mode expects a 32-bit displacement in the extracted field.
        if (typelen != 4 || tFirst == std::string::npos)
            return 0;

        int32_t disp32 = 0;
        std::memcpy(&disp32, &extracted, sizeof(disp32));

        // The CPU's RIP register points to the byte immediately after the displacement
        // field (i.e. the start of the next instruction). Convert that file offset to a
        // virtual address using the section table, then add the signed displacement to
        // get the target symbol's VA.
        const QWORD nextByteFileOffset = startAddress
                                       + matchAddr
                                       + static_cast<QWORD>(tOffset) + 4;
        const QWORD nextByteVA = fileOffsetToVA(nextByteFileOffset, peInfo);
        if (nextByteVA == 0)
            return 0;

        const int64_t resolved = static_cast<int64_t>(nextByteVA)
                               + static_cast<int64_t>(disp32);
        if (resolved < 0)
            return 0;

        return static_cast<QWORD>(resolved);
    }

    return static_cast<QWORD>(extracted);
}

QWORD EQGameScanner::findEQStructureOffset(QWORD startAddress, std::size_t blockSize, const PBYTE byteMask, const PCHAR charMask, const QWORD baseEQPointerAddress)
{
    QWORD nRet = 0;

    const std::size_t maskLen = strlen(charMask);
    if (maskLen == 0)
        return nRet;

    // Create a new, editable, copy of byteMask.
    std::vector<uint8_t> newByteMask(byteMask, byteMask + maskLen);

    // Replace the EQPointer in our byteMask with the EQPointer given as an argument.
    // The location of the EQPointer is denoted by the letter o in our character mask.
    const std::size_t oPos = std::string(charMask).find('o');
    if (oPos != std::string::npos)
    {
        // Respect the actual o-run width so we do not overwrite beyond the mask.
        std::size_t oLen = 0;
        while ((oPos + oLen) < maskLen && charMask[oPos + oLen] == 'o')
            ++oLen;

        if (oLen == sizeof(uint32_t))
        {
            const uint32_t ptr32 = static_cast<uint32_t>(baseEQPointerAddress);
            std::memcpy(newByteMask.data() + oPos, &ptr32, sizeof(ptr32));
        }
        else if (oLen == sizeof(uint64_t))
        {
            const uint64_t ptr64 = static_cast<uint64_t>(baseEQPointerAddress);
            std::memcpy(newByteMask.data() + oPos, &ptr64, sizeof(ptr64));
        }
        else
        {
            return 0;
        }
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
        if ((*charMask == 'x' || *charMask == 'o' || *charMask == 'r') && *data != *byteMask)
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

    // Feed pattern-byte count into the temporary debug output.
    g_lastPointerScanDebugInfo.patternBytes = mypattern.size();

    QWORD matchAddr = findEQPointerOffset(mystart, kScannerDebugScanWindow,
                                          (PBYTE)mypattern.c_str(), (PCHAR)mymask.c_str());

    out << entry.outputLabel << "=0x" << std::hex << matchAddr;
    appendScannerDebugLine(out);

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
        out << " # Not Found\r\n";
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

    // Dump PE header info for verification.
    {
        PEImageInfo peInfo;
        outputStream << "[PE Headers]\r\n";
        if (parsePEHeaders(peInfo))
        {
            outputStream << "ImageBase=0x" << std::hex << peInfo.imageBase << "\r\n";
            for (const auto &s : peInfo.sections)
            {
                const QWORD sectionStartVA = fileOffsetToVA(s.pointerToRawData, peInfo);
                outputStream << "  " << s.name
                             << "  VA=0x"            << std::hex << s.virtualAddress
                             << "  FileOffset=0x"    << std::hex << s.pointerToRawData
                             << "  Size=0x"          << std::hex << s.sizeOfRawData
                             << "  ComputedVA=0x"    << std::hex << sectionStartVA
                             << "\r\n";
            }
        }
        else
        {
            outputStream << "Failed to parse — not a 64-bit PE?\r\n";
        }
        outputStream << "\r\n";
    }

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
        outputStream << "Port=" << std::dec << ini_port << "\r\n\r\n";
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

    // Feed pattern-byte count into the temporary debug output.
    g_lastPointerScanDebugInfo.patternBytes = mypattern.size();

    QWORD matchAddr = findEQStructureOffset(mystart, kScannerDebugScanWindow,
                                            (PBYTE)mypattern.c_str(), (PCHAR)mymask.c_str(),
                                            baseAddr);

    out << entry.outputLabel << ":\r\n";
    appendScannerDebugLine(out);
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
        QWORD scanned    = findEQPointerOffset(mystart, kScannerDebugScanWindow,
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

