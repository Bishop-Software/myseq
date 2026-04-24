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
#include "NetworkServer.h"
#include "IniReader.h"

// ServerLogic encapsulates all business logic for the MySEQ server.
// It has no dependencies on WinAPI (no HWND, MessageBox, etc.).
// UI handlers call methods on this class and handle display/messaging separately.

class ServerLogic
{
  public:
    struct LoadConfigResult
    {
        bool success;
        std::string errorMessage;
    };

  private:
    MemReader &memReader;
    NetworkServer &netServer;
    IniReader &iniReader;
    ServerRuntimeState &runtime;

    char *iniFilePath;
    char *configIniFilePath;

  public:
    // Constructor takes references to the app components
    ServerLogic(MemReader &mem, NetworkServer &net, IniReader &ini,
                ServerRuntimeState &state);

    // Set the INI file paths (called during app initialization)
    void setIniPaths(const char *iniFile, const char *configFile);

    // --- CLIENT CONNECTION HANDLERS ---

    // Called when a client connects (FD_ACCEPT)
    // Returns true if successfully connected with eqgame, false if listening-only
    bool onClientAccepted();

    // Called when a client disconnects (FD_CLOSE)
    void onClientDisconnected();

    // Called when data is received (FD_READ)
    // Returns true if the connection should be closed, false to keep it alive
    bool onDataReceived();

    // --- CONFIG OPERATIONS ---

    // Load INI and config files
    // Returns result with success flag and error message (if failed)
    LoadConfigResult loadIniAndConfig();

    // Reload offsets from files and reinitialize the network server
    // Returns patch date string on success, empty string on failure
    std::string reloadOffsets();

    // --- ACCESSORS for UI to display ---

    const char *getPatchDate() const;

    int getServerStatus() const;

    bool isMemReaderValid() const;

    ~ServerLogic();

  private:
    // Helper: load INI file without UI side effects
    LoadConfigResult loadIniInternal();
};

