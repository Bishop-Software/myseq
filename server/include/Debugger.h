/*==============================================================================

	Copyright (C) 2006-2013  All developers at http://sourceforge.net/projects/seq

	This program is free software; you can redistribute it and/or
	modify it under the terms of the GNU General Public License
	as published by the Free Software Foundation; either version 2
	of the License, or (at your option) any later version.

	This program is distributed in the hope that it will be useful,
	but WITHOUT ANY WARRANTY; without even the implied warranty of
	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
	GNU General Public License for more details.

	You should have received a copy of the GNU General Public License
	along with this program; if not, write to the Free Software
	Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.

  ==============================================================================*/

#pragma once

#include "Common.h"

#include "MemReader.h"

#include "Spawn.h"

#include "Item.h"

#include "World.h"

#include "IniReader.h"

class Debugger

{

  public:
    enum offset_types
    {
        OT_zonename,
        OT_spawnlist,
        OT_self,
        OT_target,
        OT_ground,
        OT_world,
        OT_max
    };

  private:
    Spawn spawnParser;

    Item itemParser;

    World worldParser;

    QWORD offsets[OT_max]{};

    void applyPrimaryOffsets(const PrimaryOffsets &primaryOffsets);

    std::string ptrNames[OT_max];

    void init(IniReaderInterface *ir_intf);

    void displayCurrentOffsets();

    bool setOffset(offset_types ot, QWORD value);

    void setOffset(offset_types ot, QWORD value, std::string ptrName);

    void setOffset(bool primary, std::string userInput);

    void printMenu();

    void examineRawMemory(MemReaderInterface *mr_intf, offset_types ot);

    void processSpawn(MemReaderInterface *mr_intf, offset_types ot);

    void walkSpawnList(MemReaderInterface *mr_intf, offset_types ot, bool reverse);

    void scanForPtr(MemReaderInterface *mr_intf, QWORD pSearch, QWORD pStart, QWORD size);

    void scanForString(MemReaderInterface *mr_intf, offset_types ot, QWORD size, std::string searchStr);

    void scanForWorldFromDate(MemReaderInterface *mr_intf, offset_types ot, QWORD size, std::string args);

    void scanForUINT(MemReaderInterface *mr_intf, QWORD pStart, QWORD size, UINT length, std::string args);

    void showProcesses(MemReaderInterface *mr_intf, std::string processName);

    void scanForFloatFromTarget(MemReaderInterface *mr_intf, std::string args);

    void scanForFloatFromSelf(MemReaderInterface *mr_intf, std::string args);

    void scanForUINTFromSelf(MemReaderInterface *mr_intf, QWORD size, std::string args);

    void scanForBYTEFromTarget(MemReaderInterface *mr_intf, QWORD size, std::string args);

    void scanForBYTEFromSelf(MemReaderInterface *mr_intf, QWORD size, std::string args);

    void scanForFloatFromAddress(MemReaderInterface *mr_intf, std::string args);

    void scanForFloat(MemReaderInterface *mr_intf, std::string args, QWORD pStart, bool yankPstart);

    int tokenizeString(std::string input, std::vector<std::string> &tokens);

    int tokenizeDate(std::string input, std::vector<std::string> &tokens);

  public:
    Debugger();

    void enterDebugLoop(MemReaderInterface *mr_intf, IniReaderInterface *ir_intf);

    // Parses and dispatches a single command line.
    // Returns false when the "x" (exit) command is received.
    bool dispatchCommand(const std::string &userInput,
                         MemReaderInterface *mr_intf,
                         IniReaderInterface *ir_intf);
};
