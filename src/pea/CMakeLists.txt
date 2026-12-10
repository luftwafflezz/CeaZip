# SPDX-License-Identifier: LGPL-3.0-or-later
#
# CeaZip: PEA library (PeaZip's own format), QtCore, zlib and Botan only
# Copyright (C) 2026 _luftwaffle and CeaZip contributors

add_library(ceazip_pea STATIC
    Checksum.h
    Checksum.cpp
    PeaReader.h
    PeaReader.cpp
)
add_library(CeaZip::Pea ALIAS ceazip_pea)
target_include_directories(ceazip_pea PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(ceazip_pea PUBLIC Qt6::Core PRIVATE ZLIB::ZLIB PkgConfig::Botan ceazip_options)
