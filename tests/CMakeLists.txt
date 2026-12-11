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
    # Captured backend output used as test input.
    target_compile_definitions(${name} PRIVATE CEAZIP_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data"
                                               CEAZIP_LANG_DIR="${PROJECT_SOURCE_DIR}/lang"
                                               CEAZIP_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
    add_test(NAME ${name} COMMAND ${name})
    # GUI-free platform so tests also run on headless CI machines.
    set_tests_properties(${name} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endfunction()

ceazip_add_test(tst_appinfo)
ceazip_add_test(tst_pathutils)
ceazip_add_test(tst_stringutils)
ceazip_add_test(tst_sevenzipcommand)
ceazip_add_test(tst_sevenzipadd)
ceazip_add_test(tst_peacommand)
ceazip_add_test(tst_streamcommand)
ceazip_add_test(tst_zpaqcommand)
ceazip_add_test(tst_acecommand)
ceazip_add_test(tst_upxcommand)
ceazip_add_test(tst_foldermerge)
ceazip_add_test(tst_checksum LIBRARIES CeaZip::Pea)
ceazip_add_test(tst_peareader LIBRARIES CeaZip::Pea)
ceazip_add_test(tst_peatool LIBRARIES CeaZip::Pea)
ceazip_add_test(tst_peawriter LIBRARIES CeaZip::Pea)
ceazip_add_test(tst_rawsplit LIBRARIES CeaZip::Pea)
ceazip_add_test(tst_filehash LIBRARIES CeaZip::Pea PkgConfig::Botan)
ceazip_add_test(tst_securedelete LIBRARIES CeaZip::Pea)
ceazip_add_test(tst_sevenziplistparser)
ceazip_add_test(tst_sevenziplocator)
ceazip_add_test(tst_progressparser LIBRARIES CeaZip::Launcher)
ceazip_add_test(tst_exitcodes LIBRARIES CeaZip::Launcher)
ceazip_add_test(tst_taskrunner LIBRARIES CeaZip::Launcher)
ceazip_add_test(tst_taskdialog LIBRARIES CeaZip::App)
ceazip_add_test(tst_archivemodel LIBRARIES CeaZip::App)
ceazip_add_test(tst_mainwindow LIBRARIES CeaZip::App)
ceazip_add_test(tst_generatedtables)
ceazip_add_test(tst_filetypes)
ceazip_add_test(tst_location)
ceazip_add_test(tst_navigationhistory)
ceazip_add_test(tst_archivetree)
ceazip_add_test(tst_bookmarks)
ceazip_add_test(tst_peazipconf)
ceazip_add_test(tst_settings)
ceazip_add_test(tst_languagefile)
ceazip_add_test(tst_peaziptranslator LIBRARIES CeaZip::App)
ceazip_add_test(tst_startup LIBRARIES CeaZip::App)
ceazip_add_test(tst_languagemenu LIBRARIES CeaZip::App)
ceazip_add_test(tst_openfilters LIBRARIES CeaZip::App)
ceazip_add_test(tst_browser LIBRARIES CeaZip::App)
ceazip_add_test(tst_createarchivedialog LIBRARIES CeaZip::App)
ceazip_add_test(tst_createarchive LIBRARIES CeaZip::App)
ceazip_add_test(tst_filetools LIBRARIES CeaZip::App)

# The window runs ceazip-pea for PEA archives.
target_compile_definitions(tst_browser PRIVATE CEAZIP_PEA_DIR="$<TARGET_FILE_DIR:ceazip-pea>")
add_dependencies(tst_browser ceazip-pea)
target_compile_definitions(tst_createarchive PRIVATE CEAZIP_PEA_DIR="$<TARGET_FILE_DIR:ceazip-pea>")
add_dependencies(tst_createarchive ceazip-pea)
target_compile_definitions(tst_filetools PRIVATE CEAZIP_PEA_DIR="$<TARGET_FILE_DIR:ceazip-pea>")
add_dependencies(tst_filetools ceazip-pea)
target_compile_definitions(tst_securedelete PRIVATE CEAZIP_PEA_DIR="$<TARGET_FILE_DIR:ceazip-pea>")
add_dependencies(tst_securedelete ceazip-pea)
