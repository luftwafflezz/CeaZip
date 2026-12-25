// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: right-click menu for Thunar, GNOME Files and Caja, a plugin each
// loads
// Copyright (C) 2026 _luftwaffle and CeaZip contributors
//
// Built once for each (see ExtensionApi.h). They have no menu files a
// package can add to, as the others have (data/file-managers). It only
// starts ceazip (see app/MenuTasks.h), and uses neither Qt nor CeaZip's
// libraries.

#include "ArchiveTypes.h"
#include "ExtensionApi.h"

#include <algorithm>
#include <iterator>
#include <string>
#include <vector>

namespace {

using Arguments = std::vector<std::string>;

const char kIcon[] = "io.github.luftwafflezz.CeaZip";
// The archives of CeaZip's desktop entry, each ending in ';'.
const std::string kArchiveTypes = ";" CEAZIP_ARCHIVE_TYPES;

void run(FmMenuItem *, gpointer data)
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

void append(FmMenu *menu, const char *name, const char *label, const char *icon, Arguments arguments)
{
    FmMenuItem *item = CEAZIP_API(menu_item_new)(name, label, "", icon);
    g_signal_connect_data(item, "activate", G_CALLBACK(run), new Arguments(std::move(arguments)),
                          [](gpointer data, GClosure *) { delete static_cast<Arguments *>(data); }, GConnectFlags(0));
    CEAZIP_API(menu_append_item)(menu, item);
    g_object_unref(item);
}

// The path of a file on the disk; empty for the trash, a network place...
std::string localPath(FmFile *file)
{
    gchar *scheme = CEAZIP_API(file_info_get_uri_scheme)(file);
    const bool local = g_strcmp0(scheme, "file") == 0;
    g_free(scheme);
    if (!local)
        return {};
    GFile *location = CEAZIP_API(file_info_get_location)(file);
    gchar *path = g_file_get_path(location);
    const std::string result = path ? path : "";
    g_free(path);
    g_object_unref(location);
    return result;
}

bool isArchive(FmFile *file)
{
    gchar *type = CEAZIP_API(file_info_get_mime_type)(file);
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
GList *submenu(const char *name, FmMenu *menu)
{
    FmMenuItem *top = CEAZIP_API(menu_item_new)(name, "CeaZip", "", kIcon);
    CEAZIP_SET_SUBMENU(top, menu);
    g_object_unref(menu);
    return g_list_append(nullptr, top);
}

GList *selectionItems(GList *files)
{
    Arguments paths;
    bool archives = true;
    for (GList *each = files; each; each = each->next) {
        auto *file = static_cast<FmFile *>(each->data);
        paths.push_back(localPath(file));
        if (paths.back().empty())
            return nullptr;
        archives = archives && isArchive(file);
    }
    if (paths.empty())
        return nullptr;
    FmMenu *menu = CEAZIP_API(menu_new)();
    if (paths.size() == 1 && CEAZIP_API(file_info_is_directory)(static_cast<FmFile *>(files->data)))
        append(menu, "CeaZip::open", "Open in CeaZip", kIcon, paths);
    if (archives) {
        append(menu, "CeaZip::extract", "Extract Here", "archive-extract", with("--extract", paths));
        append(menu, "CeaZip::extract-and-trash", "Extract Here and Move Archive to Trash", "archive-extract",
               with("--extract-and-trash", paths));
    }
    append(menu, "CeaZip::add", "Add to Archive…", "archive-insert", with("--add", paths));
    return submenu("CeaZip::selection", menu);
}

GList *folderItems(FmFile *folder)
{
    const std::string path = localPath(folder);
    if (path.empty())
        return nullptr;
    FmMenu *menu = CEAZIP_API(menu_new)();
    append(menu, "CeaZip::open-here", "Open in CeaZip", kIcon, {path});
    return submenu("CeaZip::folder", menu);
}

void addMenus(gpointer interface, gpointer)
{
    auto *provider = static_cast<FmMenuProviderInterface *>(interface);
#if defined(CEAZIP_FOR_NAUTILUS)
    provider->selectionItems = [](FmMenuProvider *, GList *files) { return selectionItems(files); };
    provider->folderItems = [](FmMenuProvider *, FmFile *folder) { return folderItems(folder); };
#else
    provider->selectionItems = [](FmMenuProvider *, FmWindow *, GList *files) { return selectionItems(files); };
    provider->folderItems = [](FmMenuProvider *, FmWindow *, FmFile *folder) { return folderItems(folder); };
#endif
}

GType menuType = 0;

} // namespace

void CEAZIP_ENTRY(initialize)(FmModule *module)
{
    const GTypeInfo info = {sizeof(GObjectClass), nullptr, nullptr, nullptr, nullptr, nullptr,
                            sizeof(GObject),      0,       nullptr, nullptr};
    const GInterfaceInfo provider = {addMenus, nullptr, nullptr};
#if defined(CEAZIP_FOR_THUNAR)
    // Its type stays registered.
    thunarx_provider_plugin_set_resident(module, TRUE);
    menuType = thunarx_provider_plugin_register_type(module, G_TYPE_OBJECT, CEAZIP_MENU_TYPE, &info, GTypeFlags(0));
    thunarx_provider_plugin_add_interface(module, menuType, CEAZIP_API(menu_provider_get_type)(), &provider);
#else
    menuType = g_type_module_register_type(module, G_TYPE_OBJECT, CEAZIP_MENU_TYPE, &info, GTypeFlags(0));
    g_type_module_add_interface(module, menuType, CEAZIP_API(menu_provider_get_type)(), &provider);
#endif
}

void CEAZIP_ENTRY(shutdown)() {}

void CEAZIP_ENTRY(list_types)(const GType **types, int *count)
{
    *types = &menuType;
    *count = menuType ? 1 : 0;
}
