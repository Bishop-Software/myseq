cmake_minimum_required(VERSION 3.21)

project(MySEQServer VERSION 3.0.0 LANGUAGES CXX RC)

if(NOT WIN32)
    message(FATAL_ERROR "MySEQ server is a Windows-only project.")
endif()

set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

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
    ${SERVER_SRC_DIR}/Spawn.cpp
    ${SERVER_SRC_DIR}/stdafx.cpp
    ${SERVER_SRC_DIR}/World.cpp
)

set(SERVER_HEADERS
    ${SERVER_INCLUDE_DIR}/Common.h
    ${SERVER_INCLUDE_DIR}/Debugger.h
    ${SERVER_INCLUDE_DIR}/EQGamePatterns.h
    ${SERVER_INCLUDE_DIR}/EQGameScanner.h
    ${SERVER_INCLUDE_DIR}/IniReader.h
    ${SERVER_INCLUDE_DIR}/Item.h
    ${SERVER_INCLUDE_DIR}/MemReader.h
    ${SERVER_INCLUDE_DIR}/MySEQ.server.h
    ${SERVER_INCLUDE_DIR}/NetworkServer.h
    ${SERVER_INCLUDE_DIR}/resource.h
    ${SERVER_INCLUDE_DIR}/ServerLogic.h
    ${SERVER_INCLUDE_DIR}/Spawn.h
    ${SERVER_INCLUDE_DIR}/stdafx.h
    ${SERVER_INCLUDE_DIR}/targetver.h
    ${SERVER_INCLUDE_DIR}/World.h
)

set(SERVER_RESOURCE_FILES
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

# Keep the same static MSVC runtime flavor as the Visual Studio project.
if(MSVC)
    set_property(TARGET MySEQServer PROPERTY
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    )

    target_precompile_headers(MySEQServer PRIVATE
        "$<$<COMPILE_LANGUAGE:CXX>:${SERVER_INCLUDE_DIR}/stdafx.h>"
    )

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

