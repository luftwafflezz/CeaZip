# SPDX-License-Identifier: LGPL-3.0-or-later
#
# CeaZip: Qt Widgets application
# Copyright (C) 2026 _luftwaffle and CeaZip contributors

qt_add_executable(ceazip
    main.cpp
    MainWindow.h
    MainWindow.cpp
)

target_link_libraries(ceazip PRIVATE
    CeaZip::Core
    Qt6::Widgets
    ceazip_options
)

install(TARGETS ceazip RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
