# SPDX-License-Identifier: LGPL-3.0-or-later
#
# CeaZip: Qt Test unit tests, one executable per core module
# Copyright (C) 2026 _luftwaffle and CeaZip contributors

# ceazip_add_test(<name> SOURCES <files...> [LIBRARIES <targets...>])
# Builds tests/<name>.cpp (plus SOURCES) into an executable and registers it
# with CTest.
function(ceazip_add_test name)
    cmake_parse_arguments(ARG "" "" "SOURCES;LIBRARIES" ${ARGN})
    qt_add_executable(${name} ${name}.cpp ${ARG_SOURCES})
    target_link_libraries(${name} PRIVATE Qt6::Test CeaZip::Core ceazip_options ${ARG_LIBRARIES})
    add_test(NAME ${name} COMMAND ${name})
    # GUI-free platform so tests also run on headless CI machines.
    set_tests_properties(${name} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endfunction()

ceazip_add_test(tst_appinfo)
