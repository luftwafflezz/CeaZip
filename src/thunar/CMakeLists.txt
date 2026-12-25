# SPDX-License-Identifier: LGPL-3.0-or-later
#
# CeaZip: Thunar plugin with its right-click menu
# Copyright (C) 2026 _luftwaffle and CeaZip contributors

configure_file(ArchiveTypes.h.in "${CMAKE_CURRENT_BINARY_DIR}/ArchiveTypes.h" @ONLY)

add_library(ceazip_thunar MODULE ThunarMenu.cpp)
target_link_libraries(ceazip_thunar PRIVATE PkgConfig::Thunarx ceazip_options)
target_include_directories(ceazip_thunar PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
# A name missing would end Thunar as it loads it.
target_link_options(ceazip_thunar PRIVATE LINKER:-z,defs)
set_target_properties(ceazip_thunar PROPERTIES
    PREFIX "" OUTPUT_NAME ceazip-thunar AUTOMOC OFF AUTOUIC OFF CXX_VISIBILITY_PRESET hidden)
install(TARGETS ceazip_thunar LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}/thunarx-3)
