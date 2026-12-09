# SPDX-License-Identifier: LGPL-3.0-or-later
#
# CeaZip: compiler warnings and Qt defines shared by every CeaZip target
# Copyright (C) 2026 _luftwaffle and CeaZip contributors

# Link ceazip_options into a target to give it the project's warning level
# and Qt API restrictions.
add_library(ceazip_options INTERFACE)

# GCC and Clang (CeaZip targets Linux only for now).
target_compile_options(ceazip_options INTERFACE -Wall -Wextra -Wpedantic -Wshadow)
if(CEAZIP_WARNINGS_AS_ERRORS)
    target_compile_options(ceazip_options INTERFACE -Werror)
endif()

target_compile_definitions(ceazip_options INTERFACE
    QT_NO_CAST_TO_ASCII
    QT_NO_URL_CAST_FROM_STRING
    QT_NO_FOREACH
    QT_NO_NARROWING_CONVERSIONS_IN_CONNECT
    QT_DISABLE_DEPRECATED_UP_TO=0x060400
)
