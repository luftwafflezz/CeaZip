# SPDX-License-Identifier: LGPL-3.0-or-later
#
# CeaZip: task launcher library (runs backend programs; QtCore only)
# Copyright (C) 2026 _luftwaffle and CeaZip contributors

add_library(ceazip_launcher STATIC
    ExitCodes.h
    ExitCodes.cpp
    ProgressParser.h
    ProgressParser.cpp
    TaskRunner.h
    TaskRunner.cpp
)
add_library(CeaZip::Launcher ALIAS ceazip_launcher)

target_include_directories(ceazip_launcher PUBLIC ${PROJECT_SOURCE_DIR}/src)

target_link_libraries(ceazip_launcher
    PUBLIC Qt6::Core
    PRIVATE ceazip_options
)
