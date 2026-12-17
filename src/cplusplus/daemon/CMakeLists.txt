# File: CMakeLists.txt
# Written by: Angel Hernandez
# Description: Build for the FrankenRadio daemon (C++17, libdbus-1, threads)
#
# Copyright (c) 2025-2026 Angel Hernandez
# Licensed under the MIT License. See LICENSE in the repository root for details.
cmake_minimum_required(VERSION 3.15)
project(frankenRadio_daemon LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(PkgConfig REQUIRED)
pkg_check_modules(DBUS REQUIRED dbus-1)
find_package(Threads REQUIRED)

add_executable(frankenRadio_daemon
        src/code/BlueZClient.cpp
        src/code/DbusCore.cpp
        src/code/EventStreamer.cpp
        src/code/JsonHelper.cpp
        src/code/main.cpp
        src/code/SocketServer.cpp
        src/header/JsonHelper.h
        src/header/BluezClient.h
        src/header/SocketServer.h
        src/header/DBusConn.h
        src/header/Constants.h
        src/header/Utils.h
        src/header/DbusCore.h
        src/header/EventStreamer.h
)

target_include_directories(frankenRadio_daemon PRIVATE ${DBUS_INCLUDE_DIRS} src)
target_link_libraries(frankenRadio_daemon PRIVATE ${DBUS_LIBRARIES} Threads::Threads)
target_compile_options(frankenRadio_daemon PRIVATE ${DBUS_CFLAGS_OTHER})

