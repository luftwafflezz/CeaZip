// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for the menu plugins, in place of the file manager
// Copyright (C) 2026 _luftwaffle and CeaZip contributors
//
// Built once for each plugin. The functions a plugin expects of the file
// manager are here, exported, so none is needed; and "ceazip" is a script
// writing down its arguments.

#include "file-managers/ExtensionApi.h"

#include <QDir>
#include <QFile>
#include <QLibrary>
#include <QTemporaryDir>
#include <QTest>

#include <string>
#include <vector>

struct FmFile
{
    std::string path;
    std::string type;
    bool folder = false;
    std::string scheme = "file";
};

namespace {

struct Item
{
    std::string label;
    GObject *object = nullptr;
    FmMenu *menu = nullptr;
};

// Each item and menu a plugin makes, by its object.
std::vector<Item> items;
std::vector<std::pair<GObject *, std::vector<GObject *>>> menus;
GType providerType = 0;
GType pluginType = 0;

GType itemType()
{
    static const GType type = []() {
        const GTypeInfo info = {sizeof(GObjectClass), nullptr, nullptr, nullptr, nullptr, nullptr,
                                sizeof(GObject),      0,       nullptr, nullptr};
        const GType made = g_type_register_static(G_TYPE_OBJECT, "FakeMenuItem", &info, GTypeFlags(0));
        g_type_class_ref(made);
        g_signal_new("activate", made, G_SIGNAL_RUN_LAST, 0, nullptr, nullptr, nullptr, G_TYPE_NONE, 0);
        return made;
    }();
    return type;
}

Item &itemOf(gpointer object)
{
    for (Item &item : items) {
        if (item.object == object)
            return item;
    }
    qFatal("not an item");
}

} // namespace

extern "C" {

G_MODULE_EXPORT GType CEAZIP_API(menu_provider_get_type)()
{
    if (!providerType) {
        const GTypeInfo info = {sizeof(FmMenuProviderInterface), nullptr, nullptr, nullptr, nullptr, nullptr, 0, 0,
                                nullptr, nullptr};
        providerType = g_type_register_static(G_TYPE_INTERFACE, "FakeMenuProvider", &info, GTypeFlags(0));
    }
    return providerType;
}

G_MODULE_EXPORT char *CEAZIP_API(file_info_get_uri_scheme)(FmFile *file) { return g_strdup(file->scheme.c_str()); }
G_MODULE_EXPORT char *CEAZIP_API(file_info_get_mime_type)(FmFile *file) { return g_strdup(file->type.c_str()); }
G_MODULE_EXPORT gboolean CEAZIP_API(file_info_is_directory)(FmFile *file) { return file->folder; }
G_MODULE_EXPORT GFile *CEAZIP_API(file_info_get_location)(FmFile *file)
{
    return g_file_new_for_path(file->path.c_str());
}

G_MODULE_EXPORT FmMenu *CEAZIP_API(menu_new)()
{
    auto *menu = static_cast<GObject *>(g_object_new(G_TYPE_OBJECT, nullptr));
    menus.push_back({menu, {}});
    return reinterpret_cast<FmMenu *>(menu);
}

G_MODULE_EXPORT void CEAZIP_API(menu_append_item)(FmMenu *menu, FmMenuItem *item)
{
    for (auto &[object, inside] : menus) {
        if (object == reinterpret_cast<GObject *>(menu))
            inside.push_back(static_cast<GObject *>(g_object_ref(reinterpret_cast<GObject *>(item))));
    }
}

G_MODULE_EXPORT FmMenuItem *CEAZIP_API(menu_item_new)(const char *, const char *label, const char *, const char *)
{
    auto *object = static_cast<GObject *>(g_object_new(itemType(), nullptr));
    items.push_back({label, object, nullptr});
    return reinterpret_cast<FmMenuItem *>(object);
}

G_MODULE_EXPORT void CEAZIP_SET_SUBMENU(FmMenuItem *item, FmMenu *menu)
{
    g_object_ref(reinterpret_cast<GObject *>(menu));
    itemOf(item).menu = menu;
}

#if defined(CEAZIP_FOR_THUNAR)
G_MODULE_EXPORT void thunarx_provider_plugin_set_resident(FmModule *, gboolean) {}
G_MODULE_EXPORT GType thunarx_provider_plugin_register_type(FmModule *, GType parent, const char *name,
                                                            const GTypeInfo *info, GTypeFlags flags)
{
    return g_type_register_static(parent, name, info, flags);
}
G_MODULE_EXPORT void thunarx_provider_plugin_add_interface(FmModule *, GType type, GType interface,
                                                           const GInterfaceInfo *info)
{
    g_type_add_interface_static(type, interface, info);
}
#endif

} // extern "C"

#define CEAZIP_TEXT_(x) #x
#define CEAZIP_TEXT(x) CEAZIP_TEXT_(x)

class TestMenuPlugin : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        // As the file managers load it, but every name looked up at once.
        QLibrary plugin(QStringLiteral(CEAZIP_PLUGIN));
        plugin.setLoadHints(QLibrary::ResolveAllSymbolsHint | QLibrary::PreventUnloadHint);
        QVERIFY2(plugin.load(), qPrintable(plugin.errorString()));
        const auto initialize =
            reinterpret_cast<void (*)(FmModule *)>(plugin.resolve(CEAZIP_TEXT(CEAZIP_ENTRY(initialize))));
        const auto listTypes = reinterpret_cast<void (*)(const GType **, int *)>(
            plugin.resolve(CEAZIP_TEXT(CEAZIP_ENTRY(list_types))));
        QVERIFY(initialize && listTypes && plugin.resolve(CEAZIP_TEXT(CEAZIP_ENTRY(shutdown))));
        initialize(nullptr);
        const GType *types = nullptr;
        int count = 0;
        listTypes(&types, &count);
        QCOMPARE(count, 1);
        pluginType = types[0];
        m_provider = static_cast<GObject *>(g_object_new(pluginType, nullptr));
        QVERIFY(m_provider);
        m_menus = static_cast<FmMenuProviderInterface *>(
            g_type_interface_peek(G_OBJECT_GET_CLASS(m_provider), CEAZIP_API(menu_provider_get_type)()));
        QVERIFY(m_menus);

        QVERIFY(m_tmp.isValid());
        QFile script(m_tmp.filePath(QStringLiteral("ceazip")));
        QVERIFY(script.open(QIODevice::WriteOnly));
        script.write("#!/bin/sh\nprintf '%s\\n' \"$@\" > \"$0.tmp\" && mv \"$0.tmp\" \"$0.ran\"\n");
        script.close();
        QVERIFY(script.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        qputenv("PATH", QFile::encodeName(m_tmp.path()) + ':' + qgetenv("PATH"));
    }

    void archive()
    {
        FmFile zip{"/t/my photos.zip", "application/zip"};
        QCOMPARE(labels(selection({&zip})), (QStringList{QStringLiteral("Extract Here"),
                                                          QStringLiteral("Extract Here and Move Archive to Trash"),
                                                          QStringLiteral("Add to Archive…")}));
        QCOMPARE(run(0), QByteArray("--extract\n/t/my photos.zip\n"));
        QCOMPARE(run(1), QByteArray("--extract-and-trash\n/t/my photos.zip\n"));
        QCOMPARE(run(2), QByteArray("--add\n/t/my photos.zip\n"));
    }

    void folder()
    {
        FmFile folder{"/t/a b", "inode/directory", true};
        const QStringList expected{QStringLiteral("Open in CeaZip"), QStringLiteral("Add to Archive…")};
        QCOMPARE(labels(selection({&folder})), expected);
        QCOMPARE(run(0), QByteArray("/t/a b\n"));
        // The one shown.
        QCOMPARE(labels(shown(&folder)), QStringList{QStringLiteral("Open in CeaZip")});
        QCOMPARE(run(0), QByteArray("/t/a b\n"));
    }

    void several()
    {
        FmFile zip{"/t/a.zip", "application/zip"};
        FmFile seven{"/t/b.7z", "application/x-7z-compressed"};
        FmFile text{"/t/c.txt", "text/plain"};
        QCOMPARE(labels(selection({&zip, &seven})).size(), 3);
        QCOMPARE(run(0), QByteArray("--extract\n/t/a.zip\n/t/b.7z\n"));
        QCOMPARE(labels(selection({&zip, &text})), QStringList{QStringLiteral("Add to Archive…")});
    }

    // Only what is on the disk; and part of a type's name is not the type.
    void nothingToOffer()
    {
        FmFile trashed{"/t/a.zip", "application/zip", false, "trash"};
        QVERIFY(selection({&trashed}).empty());
        QVERIFY(shown(&trashed).empty());
        QVERIFY(selection({}).empty());
        FmFile odd{"/t/a", "application/x-"};
        QCOMPARE(labels(selection({&odd})), QStringList{QStringLiteral("Add to Archive…")});
    }

private:
    std::vector<GObject *> choices(GList *top)
    {
        m_choices.clear();
        if (top) {
            // One entry, CeaZip, and the choices in its menu.
            const Item &item = itemOf(top->data);
            if (g_list_length(top) != 1 || item.label != "CeaZip" || !item.menu)
                qFatal("not one submenu");
            for (const auto &[object, inside] : menus) {
                if (object == reinterpret_cast<GObject *>(item.menu))
                    m_choices = inside;
            }
            g_list_free(top);
        }
        return m_choices;
    }

    std::vector<GObject *> selection(const std::vector<FmFile *> &files)
    {
        GList *list = nullptr;
        for (FmFile *file : files)
            list = g_list_append(list, file);
        auto *provider = reinterpret_cast<FmMenuProvider *>(m_provider);
#if defined(CEAZIP_FOR_NAUTILUS)
        const auto found = choices(m_menus->selectionItems(provider, list));
#else
        const auto found = choices(m_menus->selectionItems(provider, nullptr, list));
#endif
        g_list_free(list);
        return found;
    }

    std::vector<GObject *> shown(FmFile *folder)
    {
        auto *provider = reinterpret_cast<FmMenuProvider *>(m_provider);
#if defined(CEAZIP_FOR_NAUTILUS)
        return choices(m_menus->folderItems(provider, folder));
#else
        return choices(m_menus->folderItems(provider, nullptr, folder));
#endif
    }

    static QStringList labels(const std::vector<GObject *> &found)
    {
        QStringList texts;
        for (GObject *object : found)
            texts << QString::fromStdString(itemOf(object).label);
        return texts;
    }

    // What ceazip is given when that choice is clicked.
    QByteArray run(size_t choice)
    {
        QFile ran(m_tmp.filePath(QStringLiteral("ceazip.ran")));
        ran.remove();
        g_signal_emit_by_name(m_choices.at(choice), "activate");
        if (!QTest::qWaitFor([&ran]() { return ran.exists(); }) || !ran.open(QIODevice::ReadOnly))
            return "did not run";
        return ran.readAll();
    }

    QTemporaryDir m_tmp;
    GObject *m_provider = nullptr;
    FmMenuProviderInterface *m_menus = nullptr;
    std::vector<GObject *> m_choices;
};

QTEST_GUILESS_MAIN(TestMenuPlugin)
#include "tst_menuplugin.moc"
