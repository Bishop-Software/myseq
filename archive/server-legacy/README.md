# Server legacy archive plan

This folder contains the archived legacy server project files while keeping the current server build path intact.

## Current supported server path
- Root solution: `MySEQ.sln`
- Current server project: `server/MySEQ.server.vcxproj`
- Current packaged server executable: `server/server.exe`

## Scope of this archive
These legacy artifacts have been archived here:
- old standalone legacy project files
- old transitional `w32` project files
- old Visual Studio `.vcproj` files
- the old monolithic legacy source file `server/myseqserverc.cpp`
- optional machine-generated Visual Studio artifacts

## Repo updates already applied before archiving
These active references were already cleaned up in the working tree:
- `server/MySEQ.server.sln` no longer references `MySEQ.server.w32`
- `zipit.lst` no longer lists the legacy server project files or `myseqserverc.cpp`
- root `Makefile` now references `server/server.exe` instead of `server/myseqserver.exe`
- `server/Makefile` now references `server.exe` instead of `myseqserver.exe`

## Archive layout
- `archive/server-legacy/README.md`
- `archive/server-legacy/manifests/move-map.tsv`
- `archive/server-legacy/manifests/dependency-impact.md`
- `archive/server-legacy/files/server/`
- `archive/server-legacy/files/vs-generated/`

## Archived files
### In `archive/server-legacy/files/server/`
- `server/MySEQ.server.vcproj`
- `server/MySEQ.server.w32.vcproj`
- `server/MySEQ.server.w32.vcxproj`
- `server/myseqserverc.sln`
- `server/myseqserverc.vcproj`
- `server/myseqserverc.vcxproj`
- `server/myseqserverc.cpp`

### In `archive/server-legacy/files/vs-generated/`
- `server/MySEQ.server.vcxproj.user`
- `server/MySEQ.server.aps`

## Files intentionally left active in `server/`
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
- `server/MySEQ.server.rc`
- `server/resource.h`
- `server/config.ini`
- `server/myseqserver.ini`
- `server/ServerReleaseNotes.html`

## Execution note
The legacy project files and legacy monolithic server source have been moved into this archive.

