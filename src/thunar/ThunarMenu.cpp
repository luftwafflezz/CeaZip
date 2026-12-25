// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: right-click menu for Thunar, a plugin it loads
// Copyright (C) 2026 _luftwaffle and CeaZip contributors
//
// Thunar's custom actions are the user's own file (uca.xml), which no
// package can add to: a plugin is the way in for everyone. It only starts
// ceazip (see app/MenuTasks.h), and uses neither Qt nor CeaZip's libraries.

#include "ArchiveTypes.h"

#include <gtk/gtk.h>

// One of its headers does not say that it is C.
extern "C" {
#include <thunarx/thunarx.h>
}

#include <algorithm>
#include <iterator>
#include <string>
#include <vector>

namespace {

struct CeaZipThunarMenu
{
    GObject parent;
};

struct CeaZipThunarMenuClass
{
    GObjectClass parent;
};

using Arguments = std::vector<std::string>;

const char kIcon[] = "io.github.luftwafflezz.CeaZip";
// The archives of CeaZip's desktop entry, each ending in ';'.
const std::string kArchiveTypes = ";" CEAZIP_ARCHIVE_TYPES;

void run(ThunarxMenuItem *, gpointer data)
{
    const auto *arguments = static_cast<const Arguments *>(data);
    std::vector<gchar *> argv{const_cast<gchar *>("ceazip")};
    std::transform(arguments->begin(), arguments->end(), std::back_inserter(argv),
                   [](const std::string &argument) { return const_cast<gchar *>(argument.c_str()); });
    argv.push_back(nullptr);
    GError *error = nullptr;
    // Without G_SPAWN_DO_NOT_REAP_CHILD, GLib looks after its end.
    if (!g_spawn_async(nullptr, argv.data(), nullptr, G_SPAWN_SEARCH_PATH, nullptr, nullptr, nullptr, &error)) {
        g_warning("CeaZip could not be started: %s", error->message);
        g_error_free(error);
    }
}

void append(ThunarxMenu *menu, const char *name, const char *label, const char *icon, Arguments arguments)
{
    ThunarxMenuItem *item = thunarx_menu_item_new(name, label, "", icon);
    g_signal_connect_data(item, "activate", G_CALLBACK(run), new Arguments(std::move(arguments)),
                          [](gpointer data, GClosure *) { delete static_cast<Arguments *>(data); }, GConnectFlags(0));
    thunarx_menu_append_item(menu, item);
    g_object_unref(item);
}

// The path of a file on the disk; empty for the trash, a network place...
std::string localPath(ThunarxFileInfo *file)
{
    gchar *scheme = thunarx_file_info_get_uri_scheme(file);
    const bool local = g_strcmp0(scheme, "file") == 0;
    g_free(scheme);
    if (!local)
        return {};
    GFile *location = thunarx_file_info_get_location(file);
    gchar *path = g_file_get_path(location);
    const std::string result = path ? path : "";
    g_free(path);
    g_object_unref(location);
    return result;
}

bool isArchive(ThunarxFileInfo *file)
{
    gchar *type = thunarx_file_info_get_mime_type(file);
    const bool found = type && kArchiveTypes.find(';' + std::string(type) + ';') != std::string::npos;
    g_free(type);
    return found;
}

Arguments with(const char *option, const Arguments &paths)
{
    Arguments all{option};
    all.insert(all.end(), paths.begin(), paths.end());
    return all;
}

// The CeaZip submenu, as a list of one.
GList *submenu(const char *name, ThunarxMenu *menu)
{
    ThunarxMenuItem *top = thunarx_menu_item_new(name, "CeaZip", "", kIcon);
    thunarx_menu_item_set_menu(top, menu);
    g_object_unref(menu);
    return g_list_append(nullptr, top);
}

GList *fileItems(ThunarxMenuProvider *, GtkWidget *, GList *files)
{
    Arguments paths;
    bool archives = true;
    for (GList *each = files; each; each = each->next) {
        auto *file = THUNARX_FILE_INFO(each->data);
        paths.push_back(localPath(file));
        if (paths.back().empty())
            return nullptr;
        archives = archives && isArchive(file);
    }
    if (paths.empty())
        return nullptr;
    ThunarxMenu *menu = thunarx_menu_new();
    if (paths.size() == 1 && thunarx_file_info_is_directory(THUNARX_FILE_INFO(files->data)))
        append(menu, "CeaZip::open", "Open in CeaZip", kIcon, paths);
    if (archives) {
        append(menu, "CeaZip::extract", "Extract Here", "archive-extract", with("--extract", paths));
        append(menu, "CeaZip::extract-and-trash", "Extract Here and Move Archive to Trash", "archive-extract",
               with("--extract-and-trash", paths));
    }
    append(menu, "CeaZip::add", "Add to Archive…", "archive-insert", with("--add", paths));
    return submenu("CeaZip::selection", menu);
}

GList *folderItems(ThunarxMenuProvider *, GtkWidget *, ThunarxFileInfo *folder)
{
    const std::string path = localPath(folder);
    if (path.empty())
        return nullptr;
    ThunarxMenu *menu = thunarx_menu_new();
    append(menu, "CeaZip::open-here", "Open in CeaZip", kIcon, {path});
    return submenu("CeaZip::folder", menu);
}

GType menuType = 0;

} // namespace

// What Thunar calls, by name.
extern "C" {

G_MODULE_EXPORT void thunar_extension_initialize(ThunarxProviderPlugin *plugin);
G_MODULE_EXPORT void thunar_extension_shutdown();
G_MODULE_EXPORT void thunar_extension_list_types(const GType **types, gint *count);

void thunar_extension_initialize(ThunarxProviderPlugin *plugin)
{
    if (const gchar *mismatch = thunarx_check_version(THUNARX_MAJOR_VERSION, THUNARX_MINOR_VERSION, 0)) {
        g_warning("CeaZip's menu does not fit this Thunar: %s", mismatch);
        return;
    }
    // Its types stay registered.
    thunarx_provider_plugin_set_resident(plugin, TRUE);
    const GTypeInfo info = {sizeof(CeaZipThunarMenuClass), nullptr, nullptr, nullptr, nullptr, nullptr,
                            sizeof(CeaZipThunarMenu),      0,       nullptr, nullptr};
    menuType = thunarx_provider_plugin_register_type(plugin, G_TYPE_OBJECT, "CeaZipThunarMenu", &info, GTypeFlags(0));
    const GInterfaceInfo provider = {[](gpointer iface, gpointer) {
                                         auto *menus = static_cast<ThunarxMenuProviderIface *>(iface);
                                         menus->get_file_menu_items = fileItems;
                                         menus->get_folder_menu_items = folderItems;
                                     },
                                     nullptr, nullptr};
    thunarx_provider_plugin_add_interface(plugin, menuType, THUNARX_TYPE_MENU_PROVIDER, &provider);
}

void thunar_extension_shutdown() {}

void thunar_extension_list_types(const GType **types, gint *count)
{
    *types = &menuType;
    *count = menuType ? 1 : 0;
}

} // extern "C"
