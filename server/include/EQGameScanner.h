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

#ifndef EQGAMESCANNER_H
#define EQGAMESCANNER_H

#include <cstdint>
#include <string>
#include <vector>

#include <windows.h> // Provides "Windows Style" Type Definitions
#include "IniReader.h"
#include "NetworkServer.h"
#include "resource.h"

/// One entry in the PE section table.
struct PESectionInfo
{
    char  name[9];           // null-terminated (IMAGE_SIZEOF_SHORT_NAME = 8)
    DWORD virtualAddress;    // RVA of section start in loaded image
    DWORD pointerToRawData;  // file byte offset of section data
    DWORD sizeOfRawData;     // size of section data in the file
};

/// Result of parsing the PE optional header and section table from the exe.
struct PEImageInfo
{
    bool  valid = false;
    QWORD imageBase = 0;
    std::vector<PESectionInfo> sections;
};

/// Results returned by ScanExecutable — caller owns all UI updates.
struct ScanResult
{
    bool        reload             = false; // ini was written; caller should reload
    bool        hasAddressMismatch = false; // scanner found new addresses; enable write button
    std::string output;                     // text to display in the results control
};

class EQGameScanner
{
  public:
    EQGameScanner();
    ~EQGameScanner();

  public:
    bool executableExists() const;
    void setExe(TCHAR *str);
    bool parsePEHeaders(PEImageInfo &out) const;
    QWORD findEQPointerOffset(QWORD startAddress, std::size_t blockSize, const PBYTE byteMask, const PCHAR charMask);
    QWORD findEQStructureOffset(QWORD startAddress, std::size_t blockSize, const PBYTE byteMask, const PCHAR charMask, const QWORD baseEQPointerAddress);
    ScanResult  ScanExecutable(IniReaderInterface *ir_intf, NetworkServerInterface *net_intf, bool write_out = false);
    std::string ScanSecondary(IniReaderInterface *ir_intf, NetworkServerInterface *net_intf);

  private:
    static bool compareData(const uint8_t *data, PBYTE byteMask, PCHAR charMask);

    // Descriptor for a primary (pointer) scan entry
    struct PrimaryPatternEntry
    {
        const char *iniSection;   // ini section to read pattern/start/mask from
        const char *iniWriteKey;  // key written under [Memory Offsets] on update
        const char *outputLabel;  // label printed in result output
        int         offsetType;   // NetworkServer::OT_* value for comparison
    };

    // Descriptor for a secondary (structure-offset) scan entry
    struct SecondaryPatternEntry
    {
        const char *iniSection;  // ini section to read pattern/start/mask from
        const char *outputLabel; // label printed in result output
    };

    bool runPrimaryScan(std::ostringstream &out, IniReaderInterface *ir_intf,
                        NetworkServerInterface *net_intf,
                        const PrimaryPatternEntry &entry, bool write_out,
                        bool &reload, bool &hasMismatch);

    void runSecondaryScan(std::ostringstream &out, IniReaderInterface *ir_intf,
                          const SecondaryPatternEntry &entry, QWORD baseAddr);

  private:
    std::string executablePath;
};

#endif // EQGAMESCANNER_H
