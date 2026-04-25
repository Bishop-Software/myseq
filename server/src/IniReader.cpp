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

#include "IniReader.h"

#include <cerrno>

#include <limits>

using std::string;
using std::vector;
using std::cout;
using std::endl;

// Macro to assist in decoding escape sequence
#define IS_HEX_CHAR(st) ((st >= _T('0')) && (st <= _T('9'))) || ((st >= _T('a')) && (st <= _T('f'))) || ((st >= _T('A')) && (st <= _T('F')))

namespace

{

bool parseUnsignedQword(const string &rawValue, QWORD &value)

{

    if (rawValue.empty())

        return false;

    errno = 0;

    const int base = (rawValue.rfind("0x", 0) == 0 || rawValue.rfind("0X", 0) == 0 || rawValue[0] == '0') ? 16 : 10;

    char *endPtr = nullptr;

    const unsigned long long parsed = strtoull(rawValue.c_str(), &endPtr, base);

    if (errno == ERANGE || endPtr == rawValue.c_str() || (endPtr != nullptr && *endPtr != '\0'))

        return false;

    value = static_cast<QWORD>(parsed);

    return true;
}

bool readRequiredUnsignedValue(IniReader *reader, const string &section, const string &entry, QWORD &outValue, vector<string> &errors)

{

    const string rawValue = reader->readStringEntry(section, entry);

    if (rawValue.empty())

    {

        errors.push_back("Missing INI key [" + section + "] " + entry + ".");

        return false;

    }

    if (!parseUnsignedQword(rawValue, outValue))

    {

        errors.push_back("Invalid numeric value for [" + section + "] " + entry + ": '" + rawValue + "'.");

        return false;

    }

    return true;
}

} // namespace

IniReader::IniReader()
{
    StartMinimized = false;
}

IniReader::~IniReader() = default;

std::string IniReader::GetPatchDate() const
{

    return patchDate;
}

void IniReader::openFile(std::string _filename)

{

    filename = _filename;

    patchDate = readStringEntry("File Info", "PatchDate");

    if (patchDate.empty())

    {
        std::ostringstream strm;
        strm << "Error: IniReader: Invalid INI file " << filename;
        throw Exception(EXCLEV_ERROR, strm.str());
    }

    else

    {

        cout << "IniReader: Reading INI file" << endl;

        cout << "IniFile: " << filename << endl;

        cout << "Patch Date: " << patchDate << endl;
    }
}

void IniReader::openConfigFile(std::string _filename)

{

    configfilename = _filename;

    UINT rtn = 0;

    rtn = GetPrivateProfileInt("Server", "StartMinimized", 0, configfilename.c_str());

    if (rtn > 0)

        SetStartMinimized(true);

    cout << "IniReader: Reading Config INI file" << endl;

    cout << "ConfigIniFile: " << configfilename << endl;
}

std::string IniReader::readStringEntry(std::string section, std::string entry, bool config)

{

    string rtn("");

    if (GetPrivateProfileString(section.c_str(), entry.c_str(), TEXT(""), buffer, sizeof(buffer), config ? configfilename.c_str() : filename.c_str()) > 0)

    {

        rtn = buffer;
    }
    else
    {
        return "";
    }

    return rtn;
}

std::string IniReader::readEscapeStrings(std::string section, std::string entry)

{

    string rtn("");
    TCHAR newbuff[1024];
    if (GetPrivateProfileString(section.c_str(), entry.c_str(), TEXT(""), newbuff, sizeof(newbuff), configfilename.c_str()) > 0)

    {
        bool inescape = false;
        bool inhex = false;
        int digits = 0;
        int p = 0;
        string in = newbuff;
        string out("");
        size_t j = in.length();
        for (size_t i = 0; i < in.length(); i++)
        {
            if (inescape == true)
            {
                if (_T(in.at(i)) == _T('x'))
                {
                    inhex = true;
                    inescape = false;
                    digits = 1;
                }
                else
                {
                    // Bad escape sequence, so reset.  Should always start with \x
                    inescape = false;
                }
            }
            else if (inhex == true)
            {
                if (IS_HEX_CHAR(_T(in.at(i))))
                {
                    // add a check to make sure they are hex digits, ie 0-9, a-f
                    if (digits++ == 2)
                    {
                        char buff[16];
                        buff[0] = '0';
                        buff[1] = 'x';
                        buff[2] = in[i - 1];
                        buff[3] = in[i];
                        buff[4] = '\0';
                        int value = strtol(buff, nullptr, 16);
                        out += char(value);
                        //buffer[p] = value;
                        //p++;
                        inhex = false;
                    }
                }
                else
                {
                    // Bad hex character, so let's not try to convert it
                    inhex = false;
                }
            }
            else if (_T(in.at(i)) == _T('\\'))
            {
                inescape = true;
            }
            else
            {
                inescape = false;
            }
        }

        rtn = out;
    }

    return rtn;
}

QWORD IniReader::readIntegerEntry(std::string section, std::string entry, bool config)

{

    QWORD rtn = 0;
    _TCHAR buffer[255];
    if (GetPrivateProfileString(section.c_str(), entry.c_str(), TEXT(""), buffer, sizeof(buffer), config ? configfilename.c_str() : filename.c_str()) > 0)

    {

        // See if number is hex (prefixed with 0x) or decimal (no prefix)

        if (buffer[0] == '0')

            rtn = strtoull(buffer, nullptr, 16);

        else

            rtn = (QWORD)atoi(buffer);
    }

    return rtn;
}

ServerConfigModel IniReader::readServerConfigModel()

{

    ServerConfigModel config;

    vector<string> errors;

    QWORD portValue = 0;

    readRequiredUnsignedValue(this, "Port", "Port", portValue, errors);

    readRequiredUnsignedValue(this, "Memory Offsets", "SpawnHeaderAddr", config.offsets.spawnList, errors);

    readRequiredUnsignedValue(this, "Memory Offsets", "CharInfo", config.offsets.self, errors);

    readRequiredUnsignedValue(this, "Memory Offsets", "TargetAddr", config.offsets.target, errors);

    readRequiredUnsignedValue(this, "Memory Offsets", "ZoneAddr", config.offsets.zoneName, errors);

    readRequiredUnsignedValue(this, "Memory Offsets", "ItemsAddr", config.offsets.ground, errors);

    readRequiredUnsignedValue(this, "Memory Offsets", "WorldAddr", config.offsets.world, errors);

    if (portValue > static_cast<QWORD>((std::numeric_limits<UINT>::max)()))

        errors.push_back("Port value is out of range for UINT.");

    else

        config.port = static_cast<UINT>(portValue);

    if (!errors.empty())

    {

        string message("Error: IniReader: Invalid INI server config.");

        for (size_t i = 0; i < errors.size(); ++i)

            message += "\n - " + errors[i];

        throw Exception(EXCLEV_ERROR, message);

    }

    return config;
}

bool IniReader::writeStringEntry(std::string section, std::string entry, std::string value, bool config)

{

    if (WritePrivateProfileString(section.c_str(), entry.c_str(), value.c_str(), config ? configfilename.c_str() : filename.c_str()) > 0)
        return true;
    else
        return false;
}

void IniReader::ToggleStartMinimized()
{
    SetStartMinimized(GetStartMinimized() == false);

    if (GetStartMinimized())

        WritePrivateProfileString("Server", "StartMinimized", TEXT("1"), configfilename.c_str());
    else

        WritePrivateProfileString("Server", "StartMinimized", TEXT("0"), configfilename.c_str());
}
