# SPDX-License-Identifier: LGPL-3.0-or-later
#
# CeaZip: the plugins with Thunar's, GNOME Files' and Caja's right-click menu
# Copyright (C) 2026 _luftwaffle and CeaZip contributors

configure_file(ArchiveTypes.h.in "${CMAKE_CURRENT_BINARY_DIR}/ArchiveTypes.h" @ONLY)

# ceazip_menu_plugin(<name> <definition> <folder the file manager loads from>)
function(ceazip_menu_plugin name definition folder)
    add_library(ceazip_${name} MODULE MenuPlugin.cpp ExtensionApi.h)
    target_link_libraries(ceazip_${name} PRIVATE PkgConfig::GLib ceazip_options)
    target_include_directories(ceazip_${name} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
    target_compile_definitions(ceazip_${name} PRIVATE ${definition})
    # The file manager's functions are found in it when it loads the plugin.
    target_link_options(ceazip_${name} PRIVATE LINKER:-z,undefs)
    set_target_properties(ceazip_${name} PROPERTIES
        PREFIX "" OUTPUT_NAME ceazip-${name} AUTOMOC OFF AUTOUIC OFF CXX_VISIBILITY_PRESET hidden)
    install(TARGETS ceazip_${name} LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}/${folder})
endfunction()

ceazip_menu_plugin(thunar CEAZIP_FOR_THUNAR thunarx-3)
ceazip_menu_plugin(nautilus CEAZIP_FOR_NAUTILUS nautilus/extensions-4)
ceazip_menu_plugin(caja CEAZIP_FOR_CAJA caja/extensions-2.0)
