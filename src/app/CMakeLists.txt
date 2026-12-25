# SPDX-License-Identifier: LGPL-3.0-or-later
#
# CeaZip: Qt Widgets application
# Copyright (C) 2026 _luftwaffle and CeaZip contributors

# Everything but main() goes in a library, so tests can use the widgets.
add_library(ceazip_app STATIC
    MainWindow.h
    MainWindow.cpp
    MainWindowPlaces.cpp
    MenuTasks.h
    MenuTasks.cpp
    CreateArchiveDialog.h
    CreateArchiveDialog.cpp
    SecureDeleteDialog.h
    SecureDeleteDialog.cpp
    SelectDialog.h
    SelectDialog.cpp
    WebSearchDialog.h
    WebSearchDialog.cpp
    ImageViewer.h
    ImageViewer.cpp
    ViewerZoom.h
    ViewerZoom.cpp
    InputDialog.h
    InputDialog.cpp
    ImageCropDialog.h
    ImageCropDialog.cpp
    ImageResizeDialog.h
    ImageResizeDialog.cpp
    ImageTools.h
    ImageTools.cpp
    SettingsDialog.h
    SettingsDialog.cpp
    KeyToolsDialog.h
    KeyToolsDialog.cpp
    ReportDialog.h
    ReportDialog.cpp
    PathsDialog.h
    PathsDialog.cpp
    TextSafety.h
    TextSafety.cpp
    Theme.h
    Theme.cpp
    AppIcon.h
    AppIcon.cpp
    CommentDialog.h
    CommentDialog.cpp
    FiltersDialog.h
    FiltersDialog.cpp
    PasswordDialog.h
    PasswordDialog.cpp
    PasswordManagerDialog.h
    PasswordManagerDialog.cpp
    SplitFileDialog.h
    SplitFileDialog.cpp
    ArchiveModel.h
    ArchiveModel.cpp
    FoldersFirstProxy.h
    FoldersFirstProxy.cpp
    TaskDialog.h
    TaskDialog.cpp
    PeaZipTranslator.h
    PeaZipTranslator.cpp
    Startup.h
    Startup.cpp
)
add_library(CeaZip::App ALIAS ceazip_app)

target_link_libraries(ceazip_app
    PUBLIC
        CeaZip::Core
        CeaZip::Launcher
        CeaZip::Pea
        Qt6::Widgets
        Qt6::Concurrent
    PRIVATE ceazip_options
)

# The icon, built in for a CeaZip that is not installed.
set(_icons "")
foreach(_size 16 32 48 64 128 256)
    set(_png "${PROJECT_SOURCE_DIR}/data/icons/hicolor/${_size}x${_size}/apps/io.github.luftwafflezz.CeaZip.png")
    set_source_files_properties("${_png}" PROPERTIES QT_RESOURCE_ALIAS "${_size}.png")
    list(APPEND _icons "${_png}")
endforeach()
qt_add_resources(ceazip_app ceazip_icons PREFIX "/icons" FILES ${_icons})

qt_add_executable(ceazip main.cpp)

target_link_libraries(ceazip PRIVATE
    CeaZip::App
    ceazip_options
)

install(TARGETS ceazip RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
