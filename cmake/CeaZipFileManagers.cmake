# SPDX-License-Identifier: LGPL-3.0-or-later
#
# CeaZip: right-click menus for the file managers
# Copyright (C) 2026 _luftwaffle and CeaZip contributors
#
# Each runs "ceazip FOLDER", "ceazip --add", "ceazip --extract" or
# "ceazip --extract-and-trash". Installed whichever file managers are there:
# a file for one that is not does nothing.

# The archives they offer to extract: those of the desktop entry.
set(_entry "${PROJECT_SOURCE_DIR}/data/io.github.luftwafflezz.CeaZip.desktop")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_entry}")
file(READ "${_entry}" _text)
string(REGEX MATCH "\nMimeType=([^\n]+)" _match "${_text}")
set(CEAZIP_ARCHIVE_TYPES "${CMAKE_MATCH_1}")
if(NOT CEAZIP_ARCHIVE_TYPES MATCHES ";$")
    message(FATAL_ERROR "No MimeType list ending in ';' in ${_entry}")
endif()

set(_source "${PROJECT_SOURCE_DIR}/data/file-managers")
set(CEAZIP_MENUS_DIR "${PROJECT_BINARY_DIR}/file-managers")

# ceazip_menus(<folder> <where in the data folder> [EXECUTABLE])
function(ceazip_menus folder destination)
    file(GLOB _templates CONFIGURE_DEPENDS "${_source}/${folder}/*.in")
    foreach(_template IN LISTS _templates)
        get_filename_component(_name "${_template}" NAME)
        string(REGEX REPLACE "\\.in$" "" _name "${_name}")
        configure_file("${_template}" "${CEAZIP_MENUS_DIR}/${folder}/${_name}" @ONLY)
        if("EXECUTABLE" IN_LIST ARGN)
            install(PROGRAMS "${CEAZIP_MENUS_DIR}/${folder}/${_name}" DESTINATION ${CMAKE_INSTALL_DATADIR}/${destination})
        else()
            install(FILES "${CEAZIP_MENUS_DIR}/${folder}/${_name}" DESTINATION ${CMAKE_INSTALL_DATADIR}/${destination})
        endif()
    endforeach()
endfunction()

# Dolphin, Konqueror and Krusader. KDE runs only those marked executable
# outside the system's folders.
ceazip_menus(kde kio/servicemenus EXECUTABLE)
ceazip_menus(nemo nemo/actions)
# PCManFM-Qt and PCManFM.
ceazip_menus(libfm file-manager/actions)

# GNOME Files and Caja, through nautilus-python and python-caja.
foreach(CEAZIP_FILE_MANAGER Nautilus Caja)
    string(TOLOWER "${CEAZIP_FILE_MANAGER}" _lower)
    configure_file("${_source}/ceazip-menu.py.in" "${CEAZIP_MENUS_DIR}/${_lower}/ceazip-${_lower}.py" @ONLY)
    install(FILES "${CEAZIP_MENUS_DIR}/${_lower}/ceazip-${_lower}.py"
            DESTINATION ${CMAKE_INSTALL_DATADIR}/${_lower}-python/extensions)
endforeach()

# Thunar's is a plugin, built when Thunar's library is there.
if(CEAZIP_THUNAR_PLUGIN)
    pkg_check_modules(Thunarx IMPORTED_TARGET thunarx-3)
    if(Thunarx_FOUND)
        add_subdirectory("${PROJECT_SOURCE_DIR}/src/thunar")
    else()
        message(STATUS "thunarx-3 not found: no right-click menu for Thunar")
    endif()
endif()
