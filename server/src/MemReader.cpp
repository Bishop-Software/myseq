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

#include "StdAfx.h"

#include "MemReader.h"

#include <Psapi.h>

using std::string;
using std::cout;
using std::endl;
using std::hex;
using std::dec;

// Runtime debug macros

#define RTDEBUG(...) \
    if (debug)       \
    cout << __VA_ARGS__ << endl

#define TO_LOWER(str) (transform(str.begin(), str.end(), str.begin(), (int (*)(int))tolower))

typedef uint64_t QWORD;

MemReader::MemReader() :

                         currentEQProcessID(0),

                         currentEQProcessHandle(nullptr),

                         currentEQProcessBaseAddress(0x140000000),

                         readCount(0)

{
}

void MemReader::resetProcessState()

{

    currentEQProcessHandle = nullptr;

    currentEQProcessID = 0;

    currentEQProcessBaseAddress = 0x140000000;

    originalFilename.clear();

    readCount = 0;
}

MemReader::~MemReader()

{

    closeProcess();
}

bool MemReader::isValid()

{
    if (currentEQProcessID == 0)
        return false;

    return (validateProcess(false));
}

DWORD MemReader::getCurrentPID()

{

    return currentEQProcessID;
}

QWORD MemReader::getCurrentBaseAddress()

{

    return currentEQProcessBaseAddress;
}

HANDLE MemReader::getCurrentHandle()
{

    return currentEQProcessHandle;
}

void MemReader::enableDebugPrivileges()

{

    // Allows this process to peek into other another processes memory space.

    TOKEN_PRIVILEGES TP, OldTP;

    LUID ALUID;

    HANDLE hToken;

    DWORD Bufferlen;

    OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES ^ TOKEN_QUERY, &hToken);

    LookupPrivilegeValue(nullptr, SE_DEBUG_NAME, &ALUID);

    TP.PrivilegeCount = 1;

    TP.Privileges[0].Luid = ALUID;

    TP.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;

    AdjustTokenPrivileges(hToken, false, &TP, sizeof(OldTP), &OldTP, &Bufferlen);

    CloseHandle(hToken);
}

/* Find the first process to match the given filename */

bool MemReader::openFirstProcess(std::string filename, bool debug)

{
    closeProcess();

    return openProcess(filename, true, debug);
}

/* Find the next process to match the given filename */

bool MemReader::openNextProcess(std::string filename, bool debug)

{

    return openProcess(filename, false, debug);
}

/* Open a process by exact PID. Useful for client-directed process switching. */

bool MemReader::openProcessByPID(DWORD pid, bool debug)
{
    if (pid == 0)
        return false;

    closeProcess();

    HANDLE processHandle = OpenProcess(PROCESS_VM_READ | PROCESS_QUERY_INFORMATION, false, pid);
    if (!processHandle)
    {
        if (debug)
            cout << "MemReader: openProcessByPID: Access denied for PID " << dec << pid << endl;
        return false;
    }

    // Resolve the exe name so validateProcess can confirm the process is still alive.
    HANDLE hSnap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (hSnap == INVALID_HANDLE_VALUE)
    {
        CloseHandle(processHandle);
        return false;
    }

    PROCESSENTRY32 pe32 = {0};
    pe32.dwSize = sizeof(PROCESSENTRY32);
    bool found = false;

    if (Process32First(hSnap, &pe32))
    {
        do
        {
            if (pe32.th32ProcessID == pid)
            {
                currentEQProcessID = pid;
                currentEQProcessHandle = processHandle;
                currentEQProcessBaseAddress = GetModuleBaseAddress(pid, pe32.szExeFile);
                originalFilename = pe32.szExeFile;
                TO_LOWER(originalFilename);
                found = true;
                break;
            }
        } while (Process32Next(hSnap, &pe32));
    }
    CloseHandle(hSnap);

    if (!found)
    {
        CloseHandle(processHandle);
        resetProcessState();
        if (debug)
            cout << "MemReader: openProcessByPID: PID " << dec << pid << " not found in process list." << endl;
        return false;
    }

    cout << "MemReader: Attached to PID " << dec << currentEQProcessID
         << " Base Address: 0x" << hex << currentEQProcessBaseAddress << endl;
    return true;
}

/* Find the first process to match the given filename */

bool MemReader::openProcess(std::string filename, bool first, bool debug)

{

    HANDLE hProcessSnap = nullptr;

    PROCESSENTRY32 pe32 = {0};

    bool okToAttach = first;

    bool rtn = false;

    //  Fill in the size of the structure before using it.

    pe32.dwSize = sizeof(PROCESSENTRY32);

    RTDEBUG("Looking for process with name: " << filename);

    TO_LOWER(filename);

    //  Take a snapshot of all processes in the system.

    hProcessSnap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);

    if (hProcessSnap == INVALID_HANDLE_VALUE)

        return false;

    RTDEBUG("hProcessSnap is 0x" << hex << hProcessSnap);

    // Walk thru each process looking for the given filename

    if (Process32First(hProcessSnap, &pe32))

    {

        do

        {

            string procExe(pe32.szExeFile);

            RTDEBUG("->Detected process with name: " << procExe);

            TO_LOWER(procExe);

            if (procExe.find(filename.c_str()) != string::npos)

            {

                /* During our walk thru matching processes, only attach to

				   a PID after we have seen our current PID. If this is our

				   initial PID, just attach immediately */

                if (!okToAttach)

                {

                    RTDEBUG("->Match found (PID:0x" << pe32.th32ProcessID << "), but we are in 'Next' mode. Continuing search...");

                    if (pe32.th32ProcessID == currentEQProcessID)

                        okToAttach = true;

                    //	currentEQProcessHandle = OpenProcess(PROCESS_VM_READ, false, currentEQProcessID);

                    //	currentEQProcessBaseAddress = GetModuleBaseAddress( pe32.th32ProcessID, pe32.szExeFile);

                    continue;
                }

                // We found a matching process that we are allowed to open

                RTDEBUG("->Match found (PID:0x" << pe32.th32ProcessID << "). Attempting to attach...");

                HANDLE processHandle = OpenProcess(PROCESS_VM_READ | PROCESS_QUERY_INFORMATION, false, pe32.th32ProcessID);

                if (processHandle)

                {

                    // Access granted. Stop searching and set 'current' values.

                    RTDEBUG("-->Access granted.");

                    closeProcess();

                    currentEQProcessID = pe32.th32ProcessID;

                    currentEQProcessHandle = processHandle;

                    currentEQProcessBaseAddress = GetModuleBaseAddress(pe32.th32ProcessID, pe32.szExeFile);

                    originalFilename = procExe;

                    rtn = true;

                    break;
                }

                else

                {

                    // Access denied. Continue search

                    RTDEBUG("-->Access denied.");

                    resetProcessState();
                }
            }

        }

        while (hProcessSnap && Process32Next(hProcessSnap, &pe32));
    }

    if (hProcessSnap)
        CloseHandle(hProcessSnap);

    if (rtn)
        cout << "MemReader: Found process ID " << dec << currentEQProcessID << " Base Address: 0x" << hex << currentEQProcessBaseAddress << endl;
    else if (first)
        cout << "MemReader: Failed to locate process '" << filename << "'" << endl;

    return rtn;
}

void MemReader::closeProcess()

{

    if (currentEQProcessHandle)

        CloseHandle(currentEQProcessHandle);

    resetProcessState();
}

bool MemReader::validateProcess(bool forceCheck)

{

    bool stillValid = true; // only return false if we check and fail

    // Every 100 checks, make sure the process is still around
    // This is now called only once for each receive.

    readCount = (readCount + 1) % 100;

    if (forceCheck || (readCount == 2))

    {

        HANDLE hProcessSnap = nullptr;

        PROCESSENTRY32 pe32 = {0};

        stillValid = false;

        //  Fill in the size of the structure before using it.

        pe32.dwSize = sizeof(PROCESSENTRY32);

        //  Take a snapshot of all processes in the system.

        hProcessSnap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);

        // Walk thru each process looking for the process ID we had before

        if (Process32First(hProcessSnap, &pe32))

        {

            do

            {

                if (currentEQProcessID != 0 && pe32.th32ProcessID == currentEQProcessID)

                {

                    string procExe(pe32.szExeFile);

                    TO_LOWER(procExe);

                    if (procExe == originalFilename)

                    {

                        stillValid = true;
                    }

                    break;
                }

            }

            while (Process32Next(hProcessSnap, &pe32));
        }

        CloseHandle(hProcessSnap);

        if (!stillValid)

            closeProcess();
    }

    return stillValid;
}

QWORD MemReader::extractPointer(QWORD offset)

{

    QWORD rtn = 0;

    SIZE_T bytesRead = 0;

    if (!currentEQProcessHandle)

        return 0;

    if (!ReadProcessMemory(currentEQProcessHandle, (void *)offset, (void *)&rtn, sizeof(rtn), &bytesRead) || bytesRead != sizeof(rtn))

        return 0;

    return rtn;
}

QWORD MemReader::extractRAWPointer(QWORD offset)

{

    QWORD rtn = 0;

    SIZE_T bytesRead = 0;

    if (!currentEQProcessHandle)

        return 0;

    if (!ReadProcessMemory(currentEQProcessHandle, (void *)(offset - 0x140000000 + currentEQProcessBaseAddress), (void *)&rtn, sizeof(rtn), &bytesRead) || bytesRead != sizeof(rtn))

        return 0;

    //cout << "offset " << offset << " currenteq " << currentEQProcessBaseAddress << endl;

    return rtn;
}

std::string MemReader::extractString(QWORD offset)
{
    char buffer[50];

    memset(buffer, 0, 50);

    if (!currentEQProcessHandle)

        return string();

    ReadProcessMemory(currentEQProcessHandle, (void *)offset, (void *)buffer, 30, nullptr);

    buffer[50 - 1] = 0;

    return (string)buffer;
}

std::string MemReader::extractString2(QWORD offset)

{
    // This one is for extracting a string that must begin with an alphanumeric
    // Zones always should begin with an alpha numeric
    string rtn("");

    char buffer[50];

    memset(buffer, 0, 50);

    ReadProcessMemory(currentEQProcessHandle, (void *)offset, (void *)buffer, 30, nullptr);

    if (isalnum(buffer[0]))
        rtn = buffer;

    return rtn;
}

bool MemReader::extractToBuffer(QWORD offset, char *buffer, UINT size)
{
    if (!currentEQProcessHandle || !buffer || size == 0)
        return false;

    //better check if we can actually read this much memory... -eqmule 12/31 2014
    //Basically if we ask ReadProcessMemory to read <size> bytes but the
    //region we read from is smaller than <size> we end up in a scenario where we dont get ANY
    //data read at all... tis fixes the bug where mobs wont show up on map for example...
    //it also explains why client will work on one machine but not on another...
    const int nSizeUpperBound = size;
    BYTE *lpAddressToReadFrom = (BYTE *)offset;
    MEMORY_BASIC_INFORMATION memInfo;
    ZeroMemory(&memInfo, sizeof(MEMORY_BASIC_INFORMATION));

    SIZE_T vret = VirtualQueryEx(currentEQProcessHandle, lpAddressToReadFrom, &memInfo, sizeof(MEMORY_BASIC_INFORMATION));

    if (vret)
    {

        int nBytesIntoRegion = (int)(lpAddressToReadFrom - (BYTE *)memInfo.BaseAddress);
        int nBytesAwayFromEnd = (int)(memInfo.RegionSize - nBytesIntoRegion);
        int ActualNumberOfBytesToRead = min(nSizeUpperBound, nBytesAwayFromEnd);
        if (ActualNumberOfBytesToRead < (int)size)
            size = ActualNumberOfBytesToRead;
    }

    if (size == 0)
        return false;

    bool rtn = false;

    rtn = (ReadProcessMemory(currentEQProcessHandle, (void *)offset, (void *)buffer, size, nullptr) != 0);
    DWORD hmm = GetLastError();
    if (rtn == false && hmm)
    {
        char *szError = 0;
        FormatMessage(FORMAT_MESSAGE_ALLOCATE_BUFFER |
                          FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                      nullptr,
                      hmm,
                      MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
                      (LPTSTR)&szError,
                      0,
                      nullptr);
        Sleep(0);
    }
    if (!rtn)
        memset(buffer, 0, size);

    return rtn;
}

float MemReader::extractFloat(QWORD offset)

{

    float rtn = 0.0f;

    if (!currentEQProcessHandle)

        return rtn;

    ReadProcessMemory(currentEQProcessHandle, (void *)offset, (void *)&rtn, 4, nullptr);

    return rtn;
}

BYTE MemReader::extractBYTE(QWORD offset)

{

    BYTE rtn = 0;

    if (!currentEQProcessHandle)

        return rtn;

    ReadProcessMemory(currentEQProcessHandle, (void *)offset, (void *)&rtn, 1, nullptr);

    return rtn;
}

UINT MemReader::extractUINT(QWORD offset)

{

    UINT rtn = 0;

    if (!currentEQProcessHandle)

        return rtn;

    ReadProcessMemory(currentEQProcessHandle, (void *)offset, (void *)&rtn, 4, nullptr);

    return rtn;
}

QWORD MemReader::GetModuleBaseAddress(DWORD iProcId, TCHAR *DLLName)
{
    HANDLE hSnap;          // Process snapshot handle.
    MODULEENTRY32 xModule; // Module information structure.

    if ((hSnap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, iProcId)) == INVALID_HANDLE_VALUE) // Creates a module
        return 0;

    xModule.dwSize = sizeof(MODULEENTRY32); // Needed for Module32First/Next to work.

    BOOL bModule = Module32First(hSnap, &xModule);
    while (bModule)
    {

        if (lstrcmpi(xModule.szModule, DLLName) == 0) // If this is the module we want...
        {
            CloseHandle(hSnap);                // Free the handle.
            return (QWORD)xModule.modBaseAddr; // return the base address.
        }

        bModule = Module32Next(hSnap, &xModule); // Loops through the rest of the modules.
    }

    CloseHandle(hSnap); // Free the handle.

    return 0; // If the result of the function is 0, it didn't find the base address.
}
