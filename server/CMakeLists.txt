cmake_minimum_required(VERSION 3.21)

project(MySEQServer VERSION 3.0.0 LANGUAGES CXX RC)

if(NOT WIN32)
    message(FATAL_ERROR "MySEQ server is a Windows-only project.")
endif()

# Note: Using C++14 (not C++17) because C++17's std::byte conflicts with Windows SDK's byte typedef.
# This conflict would cause error C2872 (ambiguous symbol) when including Windows headers.
# The ServerSessionRunner abstraction only requires C++14 features (enums, classes, std::string).
set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# For MSVC: Add Windows SDK and MSVC runtime include paths
if(MSVC)
    # Find Windows SDK include directories
    # The SDK path is typically: C:\Program Files (x86)\Windows Kits\10\include\<version>
    file(GLOB WIN_SDK_PATHS "C:/Program Files (x86)/Windows Kits/10/include/*/shared"
                             "C:/Program Files (x86)/Windows Kits/10/include/*/um"
                             "C:/Program Files (x86)/Windows Kits/10/include/*/winrt")
    if(WIN_SDK_PATHS)
        list(GET WIN_SDK_PATHS 0 WIN_SDK_SHARED_PATH)
        get_filename_component(WIN_SDK_INCLUDE_BASE "${WIN_SDK_SHARED_PATH}" DIRECTORY)
        message(STATUS "Found Windows SDK at: ${WIN_SDK_INCLUDE_BASE}")
    endif()

    # Find MSVC Runtime include directory (contains excpt.h, ctype.h, etc.)
    # We use CMAKE_CXX_COMPILER_VERSION to get the matching MSVC version when available
    # Otherwise, find the latest MSVC version
    if(DEFINED CMAKE_CXX_COMPILER_VERSION)
        set(MSVC_VERSION_PREFIX "${CMAKE_CXX_COMPILER_VERSION}")
        file(GLOB MSVC_CANDIDATES "C:/Program Files/Microsoft Visual Studio/*/*/VC/Tools/MSVC/${MSVC_VERSION_PREFIX}*/include")
        if(MSVC_CANDIDATES)
            list(GET MSVC_CANDIDATES 0 MSVC_INCLUDE_DIR)
        endif()
    endif()

    # If not found by version, do a broader search
    if(NOT MSVC_INCLUDE_DIR)
        file(GLOB MSVC_CANDIDATES "C:/Program Files/Microsoft Visual Studio/*/*/VC/Tools/MSVC/*/include"
                                  "C:/Program Files (x86)/Microsoft Visual Studio/*/*/VC/Tools/MSVC/*/include")
        if(MSVC_CANDIDATES)
            # Sort descending to get the latest version
            list(SORT MSVC_CANDIDATES COMPARE NATURAL ORDER DESCENDING)
            list(GET MSVC_CANDIDATES 0 MSVC_INCLUDE_DIR)
        endif()
    endif()

    if(MSVC_INCLUDE_DIR)
        message(STATUS "Found MSVC Runtime includes at: ${MSVC_INCLUDE_DIR}")
    endif()
endif()

set(SERVER_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/include")
set(SERVER_SRC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/src")
set(SERVER_RESOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/resources")

set(SERVER_SOURCES
    ${SERVER_SRC_DIR}/Debugger.cpp
    ${SERVER_SRC_DIR}/EQGameScanner.cpp
    ${SERVER_SRC_DIR}/IniReader.cpp
    ${SERVER_SRC_DIR}/Item.cpp
    ${SERVER_SRC_DIR}/MemReader.cpp
    ${SERVER_SRC_DIR}/MySEQ.server.cpp
    ${SERVER_SRC_DIR}/NetworkServer.cpp
    ${SERVER_SRC_DIR}/ServerLogic.cpp
    ${SERVER_SRC_DIR}/ServerSessionRunner.cpp
    ${SERVER_SRC_DIR}/Spawn.cpp
    ${SERVER_SRC_DIR}/stdafx.cpp
    ${SERVER_SRC_DIR}/World.cpp
)

set(SERVER_HEADERS
    ${SERVER_INCLUDE_DIR}/Common.h
    ${SERVER_INCLUDE_DIR}/Debugger.h
    ${SERVER_INCLUDE_DIR}/EQGameScanner.h
    ${SERVER_INCLUDE_DIR}/IniReader.h
    ${SERVER_INCLUDE_DIR}/IServerUiNotifier.h
    ${SERVER_INCLUDE_DIR}/ITrayController.h
    ${SERVER_INCLUDE_DIR}/Item.h
    ${SERVER_INCLUDE_DIR}/LoggingServerUiNotifier.h
    ${SERVER_INCLUDE_DIR}/Win32ServerUiNotifier.h
    ${SERVER_INCLUDE_DIR}/MemReader.h
    ${SERVER_INCLUDE_DIR}/NetworkServer.h
    ${SERVER_INCLUDE_DIR}/resource.h
    ${SERVER_INCLUDE_DIR}/ServerLogic.h
    ${SERVER_INCLUDE_DIR}/ServerSessionRunner.h
    ${SERVER_INCLUDE_DIR}/Spawn.h
    ${SERVER_INCLUDE_DIR}/stdafx.h
    ${SERVER_INCLUDE_DIR}/targetver.h
    ${SERVER_INCLUDE_DIR}/World.h
)

set(SERVER_RESOURCE_FILES
    ${SERVER_RESOURCE_DIR}/app.manifest
    ${SERVER_RESOURCE_DIR}/config.ini
    ${SERVER_RESOURCE_DIR}/myseqserver.ini
    ${SERVER_RESOURCE_DIR}/ServerReleaseNotes.html
    ${SERVER_RESOURCE_DIR}/MySEQ.server.ico
)

set(SERVER_RUNTIME_FILES
    ${SERVER_RESOURCE_DIR}/config.ini
    ${SERVER_RESOURCE_DIR}/myseqserver.ini
    ${SERVER_RESOURCE_DIR}/ServerReleaseNotes.html
)

add_executable(MySEQServer WIN32
    ${SERVER_SOURCES}
    ${SERVER_HEADERS}
    ${SERVER_RESOURCE_FILES}
    ${SERVER_RUNTIME_FILES}
    ${CMAKE_CURRENT_SOURCE_DIR}/MySEQ.server.rc
)

target_include_directories(MySEQServer PRIVATE
    ${SERVER_INCLUDE_DIR}
)

# For MSVC CMake builds: also include Windows SDK and MSVC runtime paths if they were found
if(MSVC)
    if(WIN_SDK_INCLUDE_BASE)
        target_include_directories(MySEQServer PRIVATE
            "${WIN_SDK_INCLUDE_BASE}/shared"
            "${WIN_SDK_INCLUDE_BASE}/um"
            "${WIN_SDK_INCLUDE_BASE}/winrt"
        )
    endif()
    if(MSVC_INCLUDE_DIR)
        target_include_directories(MySEQServer PRIVATE
            "${MSVC_INCLUDE_DIR}"
        )
    endif()
endif()

# Keep the same static MSVC runtime flavor as the Visual Studio project.
if(MSVC)
    set_property(TARGET MySEQServer PROPERTY
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    )

    # Precompiled headers disabled for CMake builds; use in Visual Studio projects
    # target_precompile_headers(MySEQServer PRIVATE
    #     "$<$<COMPILE_LANGUAGE:CXX>:${SERVER_INCLUDE_DIR}/stdafx.h>"
    # )

    target_compile_definitions(MySEQServer PRIVATE WIN32 _WINDOWS)
endif()

target_link_libraries(MySEQServer PRIVATE
    wsock32
    iphlpapi
    ws2_32
    psapi
)

set_target_properties(MySEQServer PROPERTIES
    OUTPUT_NAME "server"
)

foreach(runtime_file IN LISTS SERVER_RUNTIME_FILES)
    add_custom_command(TARGET MySEQServer POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${runtime_file}"
            "$<TARGET_FILE_DIR:MySEQServer>"
    )
endforeach()

