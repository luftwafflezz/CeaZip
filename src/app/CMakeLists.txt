# SPDX-License-Identifier: LGPL-3.0-or-later
#
# CeaZip: Qt Widgets application
# Copyright (C) 2026 _luftwaffle and CeaZip contributors

qt_add_executable(ceazip WIN32 MACOSX_BUNDLE
    main.cpp
    MainWindow.h
    MainWindow.cpp
)

set_target_properties(ceazip PROPERTIES
    OUTPUT_NAME ceazip
    MACOSX_BUNDLE_BUNDLE_NAME CeaZip
    MACOSX_BUNDLE_GUI_IDENTIFIER io.github.luftwafflezz.ceazip
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION}
)

target_link_libraries(ceazip PRIVATE
    CeaZip::Core
    Qt6::Widgets
    ceazip_options
)

install(TARGETS ceazip
    BUNDLE DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
