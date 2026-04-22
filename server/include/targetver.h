#pragma once

// Including SDKDDKVer.h defines the highest available Windows platform.

// If you wish to build your application for a previous Windows platform, include WinSDKVer.h and
// set the _WIN32_WINNT macro to the platform you wish to support before including SDKDDKVer.h.

// Note: SDKDDKVer.h is only available in Visual Studio builds with Windows SDK installed.
// CMake builds on systems without proper SDK paths configured will need to set _WIN32_WINNT manually.
#ifdef _MSC_VER
    #include <SDKDDKVer.h>
#else
    // Fallback for CMake/non-MSVC builds: target Windows 7+ if not already defined
    #ifndef _WIN32_WINNT
        #define _WIN32_WINNT 0x0601  // Windows 7 and later
    #endif
#endif
