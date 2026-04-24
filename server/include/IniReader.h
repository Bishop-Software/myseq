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

typedef uint64_t QWORD;

struct PrimaryOffsets

{

    QWORD spawnList{};

    QWORD self{};

    QWORD target{};

    QWORD zoneName{};

    QWORD ground{};

    QWORD world{};
};

struct ServerConfigModel

{

    UINT port{};

    PrimaryOffsets offsets;
};

class IniReaderInterface

{

  public:
    virtual ~IniReaderInterface() = default;

    // Loads the main INI and throws on invalid content; callers own user/service reporting.
    virtual void openFile(std::string filename) = 0;

    // Loads server config INI without direct UI side effects.
    virtual void openConfigFile(std::string filename) = 0;

    virtual std::string readStringEntry(std::string section, std::string entry, bool config = false) = 0;

    virtual QWORD readIntegerEntry(std::string section, std::string entry, bool config = false) = 0;

    // Returns validated server port + primary offsets with actionable errors for bad INI keys.
    virtual ServerConfigModel readServerConfigModel() = 0;

    virtual bool writeStringEntry(std::string section, std::string entry, std::string value, bool config = false) = 0;

    virtual std::string readEscapeStrings(std::string section, std::string entry) = 0;
};

class IniReader : public IniReaderInterface

{
  public:
    IniReader();

    ~IniReader() override;

  private:
    std::string filename;

    std::string configfilename;

    _TCHAR buffer[255]{};

    bool StartMinimized;

  public:
    void openFile(std::string filename) override;

    void openConfigFile(std::string filename) override;

    std::string readStringEntry(std::string section, std::string entry, bool config = false) override;

    std::string readEscapeStrings(std::string section, std::string entry) override;

    QWORD readIntegerEntry(std::string section, std::string entry, bool config = false) override;

    ServerConfigModel readServerConfigModel() override;

    bool writeStringEntry(std::string section, std::string entry, std::string value, bool config = false) override;

    std::string GetPatchDate() const;

    std::string patchDate;

    bool GetStartMinimized()
    {
        return StartMinimized;
    }

    void ToggleStartMinimized();

  private:
    void SetStartMinimized(bool value)
    {
        StartMinimized = value;
    }
};
