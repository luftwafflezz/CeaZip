# SPDX-License-Identifier: LGPL-3.0-or-later
#
# CeaZip: PEA library (PeaZip's own format), QtCore, zlib and Botan only
# Copyright (C) 2026 _luftwaffle and CeaZip contributors

add_library(ceazip_pea STATIC
    Checksum.h
    Checksum.cpp
    PeaCipher.h
    PeaCipher.cpp
    PeaKdf.h
    PeaKdf.cpp
    PeaReader.h
    PeaReader.cpp
    PeaTool.h
    PeaWriter.h
    PeaWriter.cpp
    RawSplit.h
    RawSplit.cpp
    FileTools.h
    FileTools.cpp
    SecureDelete.h
    SecureDelete.cpp
    PasswordList.h
    PasswordList.cpp
    PeaTool.cpp
)
add_library(CeaZip::Pea ALIAS ceazip_pea)
target_include_directories(ceazip_pea PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(ceazip_pea PUBLIC Qt6::Core PRIVATE CeaZip::Core ZLIB::ZLIB PkgConfig::Botan ceazip_options)

# ceazip-pea, run by CeaZip for tasks on PEA archives. Built beside ceazip,
# where CeaZip looks for it first.
qt_add_executable(ceazip-pea tool/main.cpp)
target_link_libraries(ceazip-pea PRIVATE ceazip_pea ceazip_options)
set_target_properties(ceazip-pea PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/src/app)
install(TARGETS ceazip-pea RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
