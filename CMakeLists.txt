# SPDX-License-Identifier: LGPL-3.0-or-later
#
# CeaZip: top-level build script
# Copyright (C) 2026 _luftwaffle and CeaZip contributors

cmake_minimum_required(VERSION 3.21)

project(CeaZip
    VERSION 0.2.0
    DESCRIPTION "Archive manager for Linux, a C++/Qt 6 translation of PeaZip"
    HOMEPAGE_URL "https://github.com/luftwafflezz/CeaZip"
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(CEAZIP_BUILD_TESTS "Build the Qt Test unit tests" ON)
option(CEAZIP_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)
option(CEAZIP_THUNAR_PLUGIN "Build Thunar's right-click menu when thunarx-3 is found" ON)

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Widgets Concurrent)
# PEA: zlib for its compression, Botan 3 for its hashes (and, later, its
# encryption), instead of translating Wolfgang Ehrhardt's library.
find_package(ZLIB REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(Botan REQUIRED IMPORTED_TARGET botan-3)
qt_standard_project_setup()

include(GNUInstallDirs)
include(cmake/CeaZipCompilerOptions.cmake)

add_subdirectory(src)

# PeaZip's language files, found by core::languageFolders() there.
install(DIRECTORY lang/ DESTINATION ${CMAKE_INSTALL_DATADIR}/ceazip/lang
        FILES_MATCHING PATTERN "*.txt")
install(FILES lang/CREDITS.md DESTINATION ${CMAKE_INSTALL_DOCDIR} RENAME TRANSLATIONS.md)

# Desktop integration: the menu entry, the software centre's description,
# the PEA file type and the icon in the hicolor theme.
install(FILES data/io.github.luftwafflezz.CeaZip.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES data/io.github.luftwafflezz.CeaZip.metainfo.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)
install(FILES data/ceazip-mime.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/mime/packages RENAME ceazip.xml)
install(DIRECTORY data/icons/hicolor DESTINATION ${CMAKE_INSTALL_DATADIR}/icons)
include(cmake/CeaZipFileManagers.cmake)

if(CEAZIP_BUILD_TESTS)
    enable_testing()
    find_package(Qt6 REQUIRED COMPONENTS Test)
    add_subdirectory(tests)
endif()
