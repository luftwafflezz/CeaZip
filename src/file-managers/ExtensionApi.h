// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: what its menu plugins use of the file managers' extension libraries
// Copyright (C) 2026 _luftwaffle and CeaZip contributors
//
// Declared here, not taken from the file managers' headers, so that building
// CeaZip needs none of them. Thunar's, GNOME Files' and Caja's libraries
// descend from one another and differ little; what is declared is the
// stable part (thunarx-3, extensions-4, extensions-2.0: another would have
// another folder). The functions are the file manager's own, there when it
// loads the plugin.
//
// One of CEAZIP_FOR_THUNAR, CEAZIP_FOR_NAUTILUS, CEAZIP_FOR_CAJA is defined.

#pragma once

#include <gio/gio.h>
#include <glib-object.h>

#if defined(CEAZIP_FOR_THUNAR)
#define CEAZIP_API(name) thunarx_##name
#define CEAZIP_SET_SUBMENU thunarx_menu_item_set_menu
#define CEAZIP_ENTRY(name) thunar_extension_##name
#define CEAZIP_MENU_TYPE "CeaZipThunarMenu"
#elif defined(CEAZIP_FOR_NAUTILUS)
#define CEAZIP_API(name) nautilus_##name
#define CEAZIP_SET_SUBMENU nautilus_menu_item_set_submenu
#define CEAZIP_ENTRY(name) nautilus_module_##name
#define CEAZIP_MENU_TYPE "CeaZipNautilusMenu"
#elif defined(CEAZIP_FOR_CAJA)
#define CEAZIP_API(name) caja_##name
#define CEAZIP_SET_SUBMENU caja_menu_item_set_submenu
#define CEAZIP_ENTRY(name) caja_module_##name
#define CEAZIP_MENU_TYPE "CeaZipCajaMenu"
#else
#error "Which file manager is this for?"
#endif

extern "C" {

struct FmFile;
struct FmMenu;
struct FmMenuItem;
struct FmMenuProvider;
struct FmWindow; // A GtkWidget.

// The start of its menu provider interface.
struct FmMenuProviderInterface
{
    GTypeInterface parent;
#if defined(CEAZIP_FOR_NAUTILUS)
    GList *(*selectionItems)(FmMenuProvider *provider, GList *files);
    GList *(*folderItems)(FmMenuProvider *provider, FmFile *folder);
#else
    GList *(*selectionItems)(FmMenuProvider *provider, FmWindow *window, GList *files);
    GList *(*folderItems)(FmMenuProvider *provider, FmWindow *window, FmFile *folder);
#endif
};

GType CEAZIP_API(menu_provider_get_type)();

char *CEAZIP_API(file_info_get_uri_scheme)(FmFile *file);
char *CEAZIP_API(file_info_get_mime_type)(FmFile *file);
gboolean CEAZIP_API(file_info_is_directory)(FmFile *file);
GFile *CEAZIP_API(file_info_get_location)(FmFile *file);

FmMenu *CEAZIP_API(menu_new)();
void CEAZIP_API(menu_append_item)(FmMenu *menu, FmMenuItem *item);
FmMenuItem *CEAZIP_API(menu_item_new)(const char *name, const char *label, const char *tip, const char *icon);
void CEAZIP_SET_SUBMENU(FmMenuItem *item, FmMenu *menu);

#if defined(CEAZIP_FOR_THUNAR)
struct FmModule; // A ThunarxProviderPlugin.
void thunarx_provider_plugin_set_resident(FmModule *plugin, gboolean resident);
GType thunarx_provider_plugin_register_type(FmModule *plugin, GType parent, const char *name, const GTypeInfo *info,
                                            GTypeFlags flags);
void thunarx_provider_plugin_add_interface(FmModule *plugin, GType type, GType interface, const GInterfaceInfo *info);
#else
using FmModule = GTypeModule;
#endif

// What the file manager calls, by name.
G_MODULE_EXPORT void CEAZIP_ENTRY(initialize)(FmModule *module);
G_MODULE_EXPORT void CEAZIP_ENTRY(shutdown)();
G_MODULE_EXPORT void CEAZIP_ENTRY(list_types)(const GType **types, int *count);

} // extern "C"
