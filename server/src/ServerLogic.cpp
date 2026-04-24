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

#include "stdafx.h"
#include "ServerLogic.h"

ServerLogic::ServerLogic(MemReader &mem, NetworkServer &net, IniReader &ini,
                         ServerRuntimeState &state)
    : memReader(mem), netServer(net), iniReader(ini), runtime(state),
      iniFilePath(nullptr), configIniFilePath(nullptr)
{
}

void ServerLogic::setIniPaths(const char *iniFile, const char *configFile)
{
    iniFilePath = const_cast<char *>(iniFile);
    configIniFilePath = const_cast<char *>(configFile);
}

ServerLogic::LoadConfigResult ServerLogic::loadIniInternal()
{
    try
    {
        iniReader.openFile(iniFilePath);
        iniReader.openConfigFile(configIniFilePath);
        return {true, ""};
    }
    catch (const Exception &ex)
    {
        // Return error without UI side-effects (no MessageBox)
        return {false, std::string(ex.c_str())};
    }
}

ServerLogic::LoadConfigResult ServerLogic::loadIniAndConfig()
{
    return loadIniInternal();
}

bool ServerLogic::onClientAccepted()
{
    // FD_ACCEPT: picks up the eqgame process if not already held, accepts the
    // incoming client, and updates status to Connected (2) or Listening (1).

    if (memReader.getCurrentPID() == 0)
        memReader.openFirstProcess("eqgame", false);

    netServer.closeClientSocket();
    netServer.openClientSocket();
    runtime.check_delay = 0;
    runtime.server_status = (memReader.getCurrentPID() == 0) ? 1 : 2;

    // Return true if connected with eqgame process
    return (memReader.getCurrentPID() != 0);
}

void ServerLogic::onClientDisconnected()
{
    // FD_CLOSE / connection-crash: closes client socket, resets status to Listening.
    netServer.closeClientSocket();
    runtime.server_status = 1;
}

bool ServerLogic::onDataReceived()
{
    // FD_READ: drives the memory-reader validity check and processes the received
    // packet. Returns true when the connection should be closed.

    if (memReader.isValid())
    {
        runtime.check_delay = 0;
        runtime.server_status = 2;
    }
    else
    {
        runtime.server_status = 1;
        runtime.check_delay = (runtime.check_delay + 1) % 10;
        if (runtime.check_delay == 2)
            memReader.openFirstProcess("eqgame", false);
    }
    return netServer.processReceivedData(&memReader);
}

std::string ServerLogic::reloadOffsets()
{
    // Reload offsets: reloads ini/config, re-initialises the network
    // server, and reopens the listener socket.

    LoadConfigResult result = loadIniAndConfig();
    if (!result.success)
    {
        // Caller will handle displaying the error message
        std::cout << result.errorMessage << std::endl;
        return "";
    }

    netServer.init(&iniReader);
    netServer.closeListenerSocket();
    runtime.running = netServer.openListenerSocket(false);

    return std::string(iniReader.patchDate.c_str());
}

const char *ServerLogic::getPatchDate() const
{
    return iniReader.patchDate.c_str();
}

int ServerLogic::getServerStatus() const
{
    return runtime.server_status;
}

bool ServerLogic::isMemReaderValid() const
{
    return memReader.isValid();
}

ServerLogic::~ServerLogic()
{
    // No cleanup needed; we don't own the member references
}

