# Dependency impact for server legacy archive

## Active references already updated
These references were cleaned up before the archive move itself:

### `server/MySEQ.server.sln`
- removed project reference to `MySEQ.server.w32.vcxproj`
- removed the associated `ProjectConfigurationPlatforms` entries

### `zipit.lst`
Removed legacy entries for:
- `server/MySEQ.server.vcproj`
- `server/MySEQ.server.w32.vcproj`
- `server/MySEQ.server.w32.vcxproj`
- `server/myseqserverc.cpp`
- `server/myseqserverc.sln`
- `server/myseqserverc.vcproj`
- `server/myseqserverc.vcxproj`

### Root `Makefile`
- changed packaged server executable from `server/myseqserver.exe` to `server/server.exe`

### `server/Makefile`
- changed packaged server executable from `myseqserver.exe` to `server.exe`

## Active references that still intentionally remain
### `MySEQ.sln`
Still references the active project only:
- `server/MySEQ.server.vcxproj`

### `myseq.xml`
Still packages and shortcuts the active server executable and config files:
- `server/server.exe`
- `server/myseqserver.ini`
- `server/config.ini`

### `server/MySEQ.server.vcxproj`
Still defines the current modular server build.

## Files that should not be moved as part of the legacy archive
- `server/MySEQ.server.vcxproj`
- `server/MySEQ.server.sln`
- `server/Makefile`
- `server/MySEQ.server.cpp`
- `server/Debugger.cpp`
- `server/EQGameScanner.cpp`
- `server/IniReader.cpp`
- `server/Item.cpp`
- `server/MemReader.cpp`
- `server/NetworkServer.cpp`
- `server/Spawn.cpp`
- `server/stdafx.cpp`
- `server/World.cpp`
- `server/Common.h`
- `server/EQGamePatterns.h`
- `server/MySEQ.server.rc`
- `server/resource.h`
- `server/config.ini`
- `server/myseqserver.ini`
- `server/ServerReleaseNotes.html`

## Follow-up after the move
After the completed file move, use these names to verify no stale active references remain outside the archive:
- `myseqserverc`
- `MySEQ.server.w32`
- `MySEQ.server.vcproj`
- `myseqserver.exe`

## Notes
The planned legacy files have been moved into `archive/server-legacy/files/`.


