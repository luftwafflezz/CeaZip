# SPDX-License-Identifier: LGPL-3.0-or-later
#
# CeaZip: core library (QtCore only, no GUI code)
# Copyright (C) 2026 _luftwaffle and CeaZip contributors

configure_file(BuildInfo.h.in ${CMAKE_CURRENT_BINARY_DIR}/generated/core/BuildInfo.h @ONLY)

add_library(ceazip_core STATIC
    AppInfo.h
    AppInfo.cpp
    PathUtils.h
    PathUtils.cpp
    StringUtils.h
    StringUtils.cpp
    DefaultTexts.h
    DefaultTexts.cpp
    FileTypeTable.h
    FileTypeTable.cpp
    FileTypes.h
    FileTypes.cpp
    Location.h
    Location.cpp
    NavigationHistory.h
    NavigationHistory.cpp
    ArchiveVolumes.h
    ArchiveVolumes.cpp
    Trash.h
    Trash.cpp
    ArchiveTree.h
    ArchiveTree.cpp
    CommandScript.h
    CommandScript.cpp
    FolderMerge.h
    FolderMerge.cpp
    Bookmarks.h
    Bookmarks.cpp
    History.h
    History.cpp
    LanguageFile.h
    LanguageFile.cpp
    PeaZipConf.h
    PeaZipConf.cpp
    PeaZipConfSchema.h
    PeaZipConfSchema.cpp
    Settings.h
    Settings.cpp
    TextLines.h
    TextLines.cpp
    Secret.h
    Secret.cpp
    ZipComment.h
    ZipComment.cpp
    Selection.h
    Selection.cpp
    PathList.h
    PathList.cpp
    RandomSecrets.h
    RandomSecrets.cpp
    ChecksumReport.h
    ChecksumReport.cpp
    WebSearch.h
    WebSearch.cpp
    NameEdits.h
    NameEdits.cpp
    ProcessScan.h
    ProcessScan.cpp
    backends/ArchiveListing.h
    backends/SevenZipCommand.h
    backends/SevenZipCommand.cpp
    backends/SevenZipAddCommand.h
    backends/SevenZipAddCommand.cpp
    backends/StreamCommand.h
    backends/StreamCommand.cpp
    backends/ZpaqCommand.h
    backends/ZpaqCommand.cpp
    backends/AceCommand.h
    backends/AceCommand.cpp
    backends/PeaCommand.h
    backends/PeaCommand.cpp
    backends/UpxCommand.h
    backends/UpxCommand.cpp
    backends/SevenZipListParser.h
    backends/SevenZipListParser.cpp
    backends/SevenZipLocator.h
    backends/SevenZipLocator.cpp
    ${CMAKE_CURRENT_BINARY_DIR}/generated/core/BuildInfo.h
)
add_library(CeaZip::Core ALIAS ceazip_core)

# Headers are included as "core/Foo.h".
target_include_directories(ceazip_core
    PUBLIC
        ${PROJECT_SOURCE_DIR}/src
        ${CMAKE_CURRENT_BINARY_DIR}/generated
)

target_link_libraries(ceazip_core
    PUBLIC Qt6::Core
    PRIVATE ceazip_options
)
