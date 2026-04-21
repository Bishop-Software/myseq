/*==============================================================================

	Copyright (C) 2006  All developers at http://sourceforge.net/projects/seq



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

// Standard library — sorted, no deprecated headers.
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

// Windows platform.
#include <windows.h>

// TODO(tech-debt): remove this and qualify all std:: uses explicitly.
using namespace std;  // NOLINT(google-build-using-namespace)

#define EXCLEV_WARNING 1
#define EXCLEV_ERROR   2

struct ServerRuntimeState
{
    bool debug_mode;
    bool console_mode;
    bool services;
    bool otherini;
    int  server_status;
    int  check_delay;
    bool running;
    bool service_running;

    ServerRuntimeState()
        : debug_mode(false),
          console_mode(false),
          services(false),
          otherini(false),
          server_status(0),
          check_delay(0),
          running(false),
          service_running(false)
    {
    }
};

class Exception : public std::string
{
  private:
    int level;

  public:
    Exception(int l, std::string s) : level(l), std::string(s)
    {
        ;
    }
};
