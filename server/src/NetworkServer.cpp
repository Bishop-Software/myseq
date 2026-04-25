/*==============================================================================
	Copyright (C) 2006 - 2013  All developers at http://sourceforge.net/projects/seq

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

#include "StdAfx.h"

#define _WINSOCK_DEPRECATED_NO_WARNINGS

#include "NetworkServer.h"
#include "IServerUiNotifier.h"
#include <stdlib.h>
#include <IPHlpApi.h>

using std::string;
using std::cout;
using std::endl;
using std::hex;
using std::dec;

NetworkServer::NetworkServer()
{
    sockAddrSize = sizeof(sockAddr);
    psockAddrIn = (sockaddr_in *)&sockAddr;
    zoneName = "StartUp";
    sockClient = INVALID_SOCKET;
    LastProcess = 0;
    change_process = false;
}

NetworkServer::~NetworkServer(void)
{
    WSACleanup();
}

void NetworkServer::listIPAddresses()
{
    TCHAR mybuffer[1024];
    mybuffer[0] = _T('\0');
    hostent *localHost;
    int j = 0;
    localHost = gethostbyname("localhost");
    for (int i = 0; localHost->h_addr_list[i] != 0; ++i)
    {
        struct in_addr addr;
        memcpy(&addr, localHost->h_addr_list[i], sizeof(struct in_addr));
        // assign our local host to the designated ip address
        if (mybuffer[0] == _T('\0'))
            sprintf_s(mybuffer, "%s", inet_ntoa(addr));
        else
            strcat_s(mybuffer, inet_ntoa(addr));
        j = j + 1;
        if (j > 10)
            break;
    }

    localHost = gethostbyname("");
    for (int i = 0; localHost->h_addr_list[i] != 0; ++i)
    {
        struct in_addr addr;
        memcpy(&addr, localHost->h_addr_list[i], sizeof(struct in_addr));
        if (mybuffer[0] == _T('\0'))
        {
            sprintf_s(mybuffer, "%s", inet_ntoa(addr));
        }
        else
        {
            strcat_s(mybuffer, "\r\n");
            strcat_s(mybuffer, inet_ntoa(addr));
        }
        j = j + 1;
        if (j > 10)
            break;
    }
    if (m_notifier)
        m_notifier->OnInfo("MySEQ Open Server: Local IP Addresses", mybuffer);
}

bool NetworkServer::openListenerSocket(bool service)
{
    WSADATA wsa;

    if (WSAStartup(MAKEWORD(1, 1), &wsa) != 0)
    {
        if (m_notifier)
            m_notifier->OnError("Failed to initialize Winsock", "Error: NetworkServer: Failed to initialize Winsock.");
        return false;
    }
    // Attempt to get a socket
    sockListener = socket(AF_INET, SOCK_STREAM, 0);
    if (sockListener == INVALID_SOCKET)
    {
        if (m_notifier)
            m_notifier->OnError("Failed to create listener socket.", "Error: NetworkServer: Error creating listener socket.");
        return false;
    }

    // Fill out the sockaddr structure with typical values
    memset(&sockAddr, 0, sockAddrSize);
    psockAddrIn->sin_family = AF_INET;

    psockAddrIn->sin_addr.s_addr = INADDR_ANY;

    // Attempt to bind the listener socket
    psockAddrIn->sin_port = htons(port);

    if (bind(sockListener, (struct sockaddr *)&sockAddr, sockAddrSize) == SOCKET_ERROR)
    {
        cout << "MySEQServer: Failed binding to port: " << port << endl;
        std::string str("Failed binding to port: ");
        std::stringstream strm;
        strm << dec << port;
        str.append(strm.str());
        str.append("\r\nCheck for a suitable port or currently running MySEQ Server.\r\nExiting.");
        if (m_notifier)
            m_notifier->OnError("WindSock Error: Failed binding to port.", str);
        return false;
    }

    // Setup the backlog
    if (service)
    {
        if (listen(sockListener, 10) == SOCKET_ERROR)
        {
            if (m_notifier)
                m_notifier->OnError("Listen request failed", "Error: NetworkServer: Listen request failed.");
            return false;
        }
    }
    else
    {
        // Setup the backlog
        if (listen(sockListener, 10) == SOCKET_ERROR)
        {
            if (m_notifier)
                m_notifier->OnError("Listen request failed", "Error: NetworkServer: Listen request failed.");
            return false;
        }
        //Switch to Non-Blocking mode
        WSAAsyncSelect(sockListener, hwnd, 1045, FD_READ | FD_CONNECT | FD_CLOSE | FD_ACCEPT);

        TCHAR active_address[128]{};
        hostent *localHost;

        localHost = gethostbyname("localhost");
        for (int i = 0; localHost->h_addr_list[i] != 0; ++i)
        {
            struct in_addr addr;
            memcpy(&addr, localHost->h_addr_list[i], sizeof(struct in_addr));
            // assign our local host to the designated ip address
            sprintf_s(active_address, "%s", inet_ntoa(addr));
            cout << "MySEQServer: Listening on " << inet_ntoa(addr) << ":" << dec << port << endl;
        }

        // use this to store the current non-localhost address being used
        in_addr current_host;
        current_host.S_un.S_addr = 0;

        localHost = gethostbyname("");
        for (int i = 0; localHost->h_addr_list[i] != 0; ++i)
        {
            struct in_addr addr;
            memcpy(&addr, localHost->h_addr_list[i], sizeof(struct in_addr));
            if (addr.s_net == 0)
            {
                //cout << "Broadcast address " << inet_ntoa(addr) << endl;
            }
            else if (addr.s_net == 127)
            {
                //cout << "Localhost " << inet_ntoa(addr) << endl;
            }
            else if (addr.s_net == 169 && addr.s_host == 254)
            {
                //cout << "Autoconfig address " << inet_ntoa(addr) << endl;
            }
            else if (addr.s_net == 192 && addr.s_host == 0)
            {
                //cout << "Test-Net-1 address " << inet_ntoa(addr) << endl;
            }
            else if (addr.s_net == 198 && addr.s_host == 51 && addr.s_lh == 100)
            {
                //cout << "Test-Net-2 address " << inet_ntoa(addr) << endl;
            }
            else if (addr.s_net == 203 && addr.s_host == 0 && addr.s_lh == 113)
            {
                //cout << "Test-Net-3 address " << inet_ntoa(addr) << endl;
            }
            else if (addr.s_net == 192 && addr.s_host == 88 && addr.s_lh == 99)
            {
                //cout << "6 to 4 anycast relays address " << inet_ntoa(addr) << endl;
            }
            else if (addr.s_net == 198 && (addr.s_host == 18 || addr.s_lh == 19))
            {
                //cout << "inter-network comms address " << inet_ntoa(addr) << endl;
            }
            else if (addr.s_net >= 224 && addr.s_net <= 240)
            {
                //cout << "Multicast / Limited broadcast address " << inet_ntoa(addr) << endl;
            }
            else
            {
                if (current_host.S_un.S_addr == 0)
                {
                    // cout << "current host is null, copying in some values." << endl;
                    memcpy(&current_host, localHost->h_addr_list[i], sizeof(struct in_addr));
                    sprintf_s(active_address, "%s", inet_ntoa(addr));
                }
                else
                {
                    // we have a value in current host
                    // do some handling for lan addresses
                    if ((addr.s_net == 192 && addr.s_host == 168) || addr.s_net == 10 || (addr.s_net == 177 && addr.s_host >= 16 && addr.s_host <= 31))
                    {
                        // we have what looks like a local lan addres
                        // 192.168.xx.xx or 10.xx.xx.xx or 176.16.xx.xx to 176.31.xx.xx
                        if ((current_host.s_net != 192 || current_host.s_host != 168) && (current_host.s_net != 10) && (current_host.s_net != 176))
                        {
                            // our current address does not look like a lan address, so set it.
                            memcpy(&current_host, localHost->h_addr_list[i], sizeof(struct in_addr));
                            //cout << "We have a new lan address." << endl;
                        }
                    }
                    // now update for better (lower) addresses on the same net/host range
                    if (addr.s_net == current_host.s_net && addr.s_host == current_host.s_host && ((addr.s_lh < current_host.s_lh) || (addr.s_lh <= current_host.s_lh && addr.s_impno <= current_host.s_impno)))
                    {
                        memcpy(&current_host, localHost->h_addr_list[i], sizeof(struct in_addr));
                        //cout << "We have an updated better address." << endl;
                    }
                }
                sprintf_s(active_address, "%s", inet_ntoa(current_host));
            }
            cout << "MySEQServer: Listening on " << inet_ntoa(addr) << ":" << dec << port << endl;
        }

        if (m_notifier)
        {
            ServerStatusSnapshot s;
            s.port = static_cast<int>(port);
            s.primaryAddress = active_address;
            m_notifier->OnStatusUpdate(s);
        }
    }
    return true;
}

void NetworkServer::openClientSocket()
{
    // Wait for incoming connections
    sockClient = accept(sockListener, &sockAddr, &sockAddrSize);

    if (sockClient == INVALID_SOCKET)
    {
        if (m_notifier)
            m_notifier->OnError("Error with connection request", "Error: NetworkServer: Error with connection request.");
        std::ostringstream strm;
        strm << "Error: NetworkServer: Error with connection request 0x" << dec << WSAGetLastError();
        throw Exception(EXCLEV_ERROR, strm.str());
    }
    zoneName = "StartUp";
    if (m_notifier)
    {
        ServerStatusSnapshot s;
        s.clearZoneAndName = true;
        m_notifier->OnStatusUpdate(s);
    }

    cout << "MySEQServer: New connection from: " << inet_ntoa(psockAddrIn->sin_addr) << endl;}

void NetworkServer::closeClientSocket()
{
    if (sockClient != INVALID_SOCKET)
    {
        cout << "MySEQServer: Closing client socket" << endl
             << endl;
        closesocket(sockClient);
        sockClient = INVALID_SOCKET;
    }
}

void NetworkServer::closeListenerSocket()
{
    cout << "MySEQServer: Closing listener socket" << endl
         << endl;
    closesocket(sockListener);
    sockListener = INVALID_SOCKET;
}
bool NetworkServer::requestContains(inc_packet_types pt)
{
    return ((clientRequest & pt) != 0);
}

std::string NetworkServer::getCharName(MemReaderInterface *mr_intf)
{
    // get current character name
    string rtn = "";
    QWORD pTemp = 0;
    QWORD nameOff;

    if (offsets[OT_self])
        pTemp = mr_intf->extractRAWPointer(offsets[OT_self]);

    nameOff = spawnParser.offsets[spawnParser.OT_name];
    if (pTemp)
    {
        rtn = mr_intf->extractString(pTemp + nameOff);
    }
    return rtn;
}

void NetworkServer::setOffset(offset_types ot, QWORD value)
{
    offsets[ot] = value;
}

void NetworkServer::applyPrimaryOffsets(const PrimaryOffsets &primaryOffsets)
{
    setOffset(OT_spawnlist, primaryOffsets.spawnList);
    setOffset(OT_self, primaryOffsets.self);
    setOffset(OT_target, primaryOffsets.target);
    setOffset(OT_zonename, primaryOffsets.zoneName);
    setOffset(OT_ground, primaryOffsets.ground);
    setOffset(OT_world, primaryOffsets.world);
}

void NetworkServer::init(IniReaderInterface *ir_intf)
{
    spawnParser.init(ir_intf);
    itemParser.init(ir_intf);
    worldParser.init(ir_intf);

    const ServerConfigModel config = ir_intf->readServerConfigModel();
    port = config.port;
    applyPrimaryOffsets(config.offsets);

    if (m_notifier)
    {
        char buf[32];
        ServerStatusSnapshot s;
        sprintf_s(buf, "0x%llx", offsets[OT_spawnlist]);  s.spawnListAddr = buf;
        sprintf_s(buf, "0x%llx", offsets[OT_self]);        s.selfAddr      = buf;
        sprintf_s(buf, "0x%llx", offsets[OT_target]);      s.targetAddr    = buf;
        sprintf_s(buf, "0x%llx", offsets[OT_zonename]);    s.zoneNameAddr  = buf;
        sprintf_s(buf, "0x%llx", offsets[OT_ground]);      s.groundAddr    = buf;
        sprintf_s(buf, "0x%llx", offsets[OT_world]);       s.worldAddr     = buf;
        m_notifier->OnStatusUpdate(s);
    }

    cout << "MySEQServer: Port value and memory offsets read in." << endl;
}

void NetworkServer::enterReceiveLoop(MemReaderInterface *mr_intf)
{
    bool exitLoop = false;

    while (!exitLoop)
    {
        exitLoop = processReceivedData(mr_intf);
    }
}

QWORD NetworkServer::current_offset(int type)
{
    return offsets[(offset_types)type];
}

bool NetworkServer::processReceivedData(MemReaderInterface *mr_intf)
{
    int bytesRecvd;
    int numSpawns = 0, numItems = 0;

    quickInfo = false;

    if (LastProcess != mr_intf->getCurrentPID())
    {
        quickInfo = true;
        LastProcess = mr_intf->getCurrentPID();
    }

    // Wait for request from the client
    bytesRecvd = recv(sockClient, (char *)&clientRequest, sizeof(clientRequest), 0);

    if (bytesRecvd == 0 || bytesRecvd == SOCKET_ERROR || bytesRecvd != sizeof(clientRequest))
        return true;

    // If the previous tick requested a process switch, the payload IS the target PID.
    if (change_process)
        return handleSetProcess(mr_intf);

    if (!mr_intf->isValid())
    {
        // No valid process — send a keepalive and continue.
        spawnParser.packNetBufferRaw(OPT_process, 0);
        spawnParser.pushNetBuffer();
        flushNetBuffer(numSpawns, numItems);
        return false;
    }

    if (requestContains(IPT_getproc))
        handleGetProcess(mr_intf);

    if (requestContains(IPT_setproc))
    {
        change_process = true;
        return false; // client does not expect a return packet this tick
    }

    if (requestContains(IPT_zone))
        handleZone(mr_intf, numSpawns);

    if (requestContains(IPT_self))
        handleSelf(mr_intf);

    if (requestContains(IPT_spawns))
        handleSpawnList(mr_intf, numSpawns);

    if (requestContains(IPT_target))
        handleTarget(mr_intf);

    if (requestContains(IPT_ground))
        handleGroundItems(mr_intf, numItems);

    if (requestContains(IPT_world))
        handleWorld(mr_intf);

    flushNetBuffer(numSpawns, numItems);
    return false;
}

// ---------------------------------------------------------------------------
// resetConnectionState — clear zone/name and force re-query next tick.
// ---------------------------------------------------------------------------
void NetworkServer::resetConnectionState()
{
    zoneName = "StartUp";
    if (m_notifier)
    {
        ServerStatusSnapshot s;
        s.clearZoneAndName = true;
        m_notifier->OnStatusUpdate(s);
    }
}

// ---------------------------------------------------------------------------
// Packet handlers
// ---------------------------------------------------------------------------

bool NetworkServer::handleSetProcess(MemReaderInterface *mr_intf)
{
    const DWORD targetPID = static_cast<DWORD>(clientRequest);
    const DWORD originalPID = mr_intf->getCurrentPID();

    cout << "MySEQServer: Switching to PID 0x" << hex << targetPID << endl;

    // Attempt a direct open by the exact PID the client requested.
    MemReader *concreteReader = dynamic_cast<MemReader *>(mr_intf);
    bool switched = false;

    if (concreteReader && concreteReader->openProcessByPID(targetPID))
    {
        switched = true;
    }
    else
    {
        // PID not directly accessible — walk available eqgame processes and
        // pick the one matching the requested PID.
        mr_intf->openFirstProcess("eqgame", false);
        while (mr_intf->isValid())
        {
            if (mr_intf->getCurrentPID() == targetPID)
            {
                switched = true;
                break;
            }
            if (!mr_intf->openNextProcess("eqgame", false))
                break;
        }
    }

    if (switched)
    {
        resetConnectionState();
    }
    else
    {
        // Could not find the requested PID. Fall back to any available process.
        cout << "MySEQServer: PID 0x" << hex << targetPID
             << " not found. Falling back to first available eqgame process." << endl;
        if (mr_intf->openFirstProcess("eqgame", false))
        {
            // Only reset if we actually moved to a different process.
            if (mr_intf->getCurrentPID() != originalPID)
                resetConnectionState();
        }
    }

    change_process = false;
    return false;
}

void NetworkServer::handleGetProcess(MemReaderInterface *mr_intf)
{
    QWORD pTemp = 0;
    MemReader tempMemReader;

    tempMemReader.openFirstProcess("eqgame");
    while (tempMemReader.isValid())
    {
        if (offsets[OT_self])
            pTemp = tempMemReader.extractRAWPointer(offsets[OT_self]);

        if (pTemp)
        {
            if (tempMemReader.extractToBuffer(pTemp, spawnParser.rawBuffer.data(), spawnParser.largestOffset))
            {
                spawnParser.packNetBufferRaw(OPT_process, tempMemReader.getCurrentPID());
                spawnParser.pushNetBuffer();
            }
        }

        if (!tempMemReader.openNextProcess("eqgame"))
            break;
    }
}

void NetworkServer::handleZone(MemReaderInterface *mr_intf, int & /*numSpawns*/)
{
    string newZoneName;

    if (offsets[OT_zonename])
        newZoneName = mr_intf->extractString2(offsets[OT_zonename] - 0x140000000 + (QWORD)mr_intf->getCurrentBaseAddress());

    // Only send zonename response if the zone changed.
    if (newZoneName != zoneName)
    {
        quickInfo = true;
        zoneName = newZoneName;
        if (zoneName != "StartUp")
            loopCount = 50; // force spawn-count refresh
        if (m_notifier)
        {
            ServerStatusSnapshot s;
            if (zoneName != "StartUp")
            {
                s.zone = zoneName;
                s.characterName = getCharName(mr_intf);
            }
            else
            {
                s.clearZoneAndName = true;
            }
            m_notifier->OnStatusUpdate(s);
        }
        spawnParser.packNetBufferStrings(OPT_zone, zoneName, "");
        spawnParser.pushNetBuffer();
    }

    if (quickInfo)
        cout << "MySEQServer: Zonename is " << newZoneName << endl;
}

void NetworkServer::handleSelf(MemReaderInterface *mr_intf)
{
    QWORD pTemp = 0;

    if (offsets[OT_self])
        pTemp = mr_intf->extractRAWPointer(offsets[OT_self]);

    if (quickInfo)
        cout << "MySEQServer: pSelf is 0x" << hex << pTemp << endl;

    if (pTemp)
        if (mr_intf->extractToBuffer(pTemp, spawnParser.rawBuffer.data(), spawnParser.largestOffset))
        {
            spawnParser.packNetBufferRaw(OPT_self, pTemp);
            spawnParser.pushNetBuffer();
        }
}

void NetworkServer::handleSpawnList(MemReaderInterface *mr_intf, int &numSpawns)
{
    int maxLoop;
    QWORD pTemp = 0, pTemp2 = 0;

    if (offsets[OT_spawnlist])
        pTemp = pTemp2 = mr_intf->extractRAWPointer(offsets[OT_spawnlist]);
    cout << "ptemp " << pTemp << " pTemp2 " << pTemp2 << endl;

    /* As of TSS, after shrouds or hover, this pointer may point to a spawn in the
       middle of the list. Back up to the top of the spawn list. */
    for (maxLoop = 0; maxLoop < 2000; maxLoop++)
    {
        if (mr_intf->extractToBuffer(pTemp, spawnParser.rawBuffer.data(), spawnParser.largestOffset))
        {
            if (spawnParser.extractPrevPointer())
            {
                pTemp = spawnParser.extractPrevPointer();
                cout << "pTemp extract " << pTemp << " raw " << static_cast<const void *>(spawnParser.rawBuffer.data()) << " largest offset " << spawnParser.largestOffset << endl;
            }
            else
                break;
        }
    }

    if (quickInfo)
    {
        cout << "MySEQServer: pSpawnlist is 0x" << hex << pTemp << endl;
        if (maxLoop == 2000)
            cout << "MySEQServer: Warning: maxLoop reached finding pSpawnlist!" << endl;
        if (pTemp != pTemp2)
            cout << "MySEQServer: pSpawnlist changed from INI setting of 0x" << hex << pTemp2 << " to " << pTemp << endl;
    }
    loopCount++;

    while (pTemp)
    {
        if (mr_intf->extractToBuffer(pTemp, spawnParser.rawBuffer.data(), spawnParser.largestOffset))
        {
            spawnParser.packNetBufferRaw(OPT_spawns, pTemp);
            spawnParser.pushNetBuffer();
            numSpawns++;
            pTemp = spawnParser.extractNextPointer();
        }
        else
            pTemp = 0;
    }

    if (loopCount > 20)
    {
        // Refresh GUI spawn/item counts.
        if (offsets[OT_spawnlist])
            pTemp = mr_intf->extractRAWPointer(offsets[OT_spawnlist]);

        for (maxLoop = 0; maxLoop < 2000; maxLoop++)
        {
            if (mr_intf->extractToBuffer(pTemp, spawnParser.rawBuffer.data(), spawnParser.largestOffset))
            {
                if (spawnParser.extractPrevPointer())
                    pTemp = spawnParser.extractPrevPointer();
                else
                    break;
            }
        }

        BYTE result;
        int pcNum = 0, npcNum = 0, corpseNum = 0;
        while (pTemp)
        {
            if (mr_intf->extractToBuffer(pTemp, spawnParser.rawBuffer.data(), spawnParser.largestOffset))
            {
                result = spawnParser.extractRawByte(spawnParser.OT_type);
                switch (result)
                {
                case 0:  pcNum++;     break;
                case 1:  npcNum++;    break;
                default: corpseNum++; break;
                }
                pTemp = spawnParser.extractNextPointer();
            }
            else
                pTemp = 0;
        }

        if (m_notifier)
        {
            ServerStatusSnapshot s;
            s.npcCount    = npcNum;
            s.pcCount     = pcNum;
            s.corpseCount = corpseNum;
            m_notifier->OnStatusUpdate(s);
        }
    }
}

void NetworkServer::handleTarget(MemReaderInterface *mr_intf)
{
    QWORD pTemp = 0;

    if (offsets[OT_target])
        pTemp = mr_intf->extractRAWPointer(offsets[OT_target]);

    if (quickInfo)
        cout << "MySEQServer: pTarget is 0x" << hex << pTemp << endl;

    if (pTemp)
    {
        if (mr_intf->extractToBuffer(pTemp, spawnParser.rawBuffer.data(), spawnParser.largestOffset))
        {
            spawnParser.packNetBufferRaw(OPT_target, pTemp);
            spawnParser.pushNetBuffer();
        }
        else
        {
            spawnParser.packNetBufferEmpty(OPT_target, pTemp);
            spawnParser.pushNetBuffer();
        }
    }
    else
    {
        spawnParser.packNetBufferEmpty(OPT_target, pTemp);
        spawnParser.pushNetBuffer();
    }
}

void NetworkServer::handleGroundItems(MemReaderInterface *mr_intf, int &numItems)
{
    QWORD pTemp = 0, pTemp2 = 0;
    UINT nameOff = itemParser.offsets[itemParser.OT_name];
    string itName;

    if (offsets[OT_ground])
        pTemp2 = mr_intf->extractRAWPointer(offsets[OT_ground]);

    if (pTemp2)
        itName = mr_intf->extractString(pTemp2 + nameOff);

    if (itName.compare(0, 2, "IT") == 0)
        pTemp = pTemp2;
    else if (pTemp2)
        pTemp = mr_intf->extractPointer(pTemp2);

    if (quickInfo)
        cout << "MySEQServer: pItems is 0x" << hex << pTemp << endl;

    while (pTemp)
    {
        if (mr_intf->extractToBuffer(pTemp, itemParser.rawBuffer.data(), itemParser.largestOffset))
        {
            itemParser.packItemBuffer(OPT_ground);
            spawnParser.packNetBufferFrom(itemParser);
            spawnParser.pushNetBuffer();
            numItems++;
            if ((numItems > 300) || (pTemp == itemParser.extractNextPointer()))
                pTemp = 0;
            else
                pTemp = itemParser.extractNextPointer();
        }
        else
            pTemp = 0;
    }

    if (loopCount > 20)
    {
        if (m_notifier)
        {
            ServerStatusSnapshot s;
            s.itemCount = numItems;
            m_notifier->OnStatusUpdate(s);
        }
        loopCount = 0;
    }
}

void NetworkServer::handleWorld(MemReaderInterface *mr_intf)
{
    QWORD pTemp = 0;

    if (offsets[OT_world])
        pTemp = mr_intf->extractRAWPointer(offsets[OT_world]);

    if (quickInfo)
        cout << "MySEQServer: pWorldInfo is 0x" << hex << pTemp << endl;

    if (pTemp)
        if (mr_intf->extractToBuffer(pTemp, worldParser.rawBuffer.data(), worldParser.largestOffset))
        {
            worldParser.packWorldBuffer(OPT_world);
            spawnParser.packNetBufferWorld(worldParser);
            spawnParser.pushNetBuffer();
        }
}

void NetworkServer::flushNetBuffer(int numSpawns, int numItems)
{
    int numElements = spawnParser.getNetBufferSize();

    send(sockClient, (char *)&numElements, sizeof(numElements), 0);

    if (numElements)
    {
        if (quickInfo)
            cout << "MySEQServer: numSpawns(" << dec << numSpawns << ") numItems(" << numItems << ")" << endl;

        send(sockClient, (char *)spawnParser.getNetBufferStart(), numElements * sizeof(netBuffer_t), 0);
        spawnParser.clearNetBuffer();
    }
}

