// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for core/Settings
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "core/Bookmarks.h"
#include "core/PeaZipConf.h"
#include "core/Settings.h"

#include <QDateTime>
#include <QFile>
#include <QSettings>
#include <QTemporaryDir>
#include <QTest>

using namespace ceazip::core;

Q_DECLARE_METATYPE(ceazip::core::ArchiveView)

namespace {

PeaZipConfData confWith(const QHash<QString, QString> &values)
{
    PeaZipConfData data;
    data.stop = PeaZipConfData::Stop::EndOfLayout;
    data.values = values;
    return data;
}

} // namespace

class TestSettings : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        m_dir = std::make_unique<QTemporaryDir>();
        QVERIFY(m_dir->isValid());
        m_path = m_dir->filePath(QStringLiteral("CeaZip.conf"));
    }

    void defaults()
    {
        Settings settings(m_path);
        QCOMPARE(settings.languageFile(), QStringLiteral("default.txt"));
        QCOMPARE(settings.overwritePolicy(), OverwritePolicy::Skip);
        QVERIFY(!settings.peazipImported());
    }

    void browseDefaults()
    {
        Settings settings(m_path);
        QVERIFY(settings.browsePackages());
        QCOMPARE(settings.archiveView(), ArchiveView::Browse);
    }

    void browseRoundTrip()
    {
        {
            Settings settings(m_path);
            settings.setBrowsePackages(false);
            settings.setArchiveView(ArchiveView::Flat);
            settings.sync();
        }
        Settings settings(m_path);
        QVERIFY(!settings.browsePackages());
        QCOMPARE(settings.archiveView(), ArchiveView::Flat);
        QSettings raw(m_path, QSettings::IniFormat);
        QCOMPARE(raw.value(QStringLiteral("browse/archiveView")).toString(), QStringLiteral("flat"));
    }

    void importsBrowseSettings_data()
    {
        QTest::addColumn<QString>("forcebrowse");
        QTest::addColumn<bool>("browsePackages");
        QTest::addColumn<QString>("browserstyle");
        QTest::addColumn<ArchiveView>("view");

        QTest::newRow("browse, last used browse") << "1" << true << "20" << ArchiveView::Browse;
        QTest::newRow("no packages, browser") << "0" << false << "0" << ArchiveView::Browse;
        QTest::newRow("flat") << "1" << true << "1" << ArchiveView::Flat;
        QTest::newRow("last used flat") << "0" << false << "21" << ArchiveView::Flat;
        // Values PeaZip would not write are skipped: the defaults stay.
        QTest::newRow("not valid") << "7" << true << "7" << ArchiveView::Browse;
        QTest::newRow("missing") << "" << true << "" << ArchiveView::Browse;
    }

    void importsBrowseSettings()
    {
        QFETCH(QString, forcebrowse);
        QFETCH(bool, browsePackages);
        QFETCH(QString, browserstyle);
        QFETCH(ArchiveView, view);
        QHash<QString, QString> values;
        if (!forcebrowse.isEmpty())
            values.insert(QStringLiteral("forcebrowse"), forcebrowse);
        if (!browserstyle.isEmpty())
            values.insert(QStringLiteral("browserstyle"), browserstyle);
        Settings settings(m_path);
        settings.importPeaZipConf(confWith(values), QStringLiteral("/p/conf.txt"));
        QCOMPARE(settings.browsePackages(), browsePackages);
        QCOMPARE(settings.archiveView(), view);
    }

    void importVersion()
    {
        Settings settings(m_path);
        QCOMPARE(settings.importVersion(), 0);
        settings.importPeaZipConf(confWith({}), QStringLiteral("/p/conf.txt"));
        QCOMPARE(settings.importVersion(), Settings::kImportVersion);
        QCOMPARE(Settings::kImportVersion, 3);
    }

    void olderImportGetsNewKeys()
    {
        {
            // What CeaZip wrote after importing before versions existed,
            // with the language changed since.
            QSettings raw(m_path, QSettings::IniFormat);
            raw.setValue(QStringLiteral("import/peazipConf"), QStringLiteral("/p/conf.txt"));
            raw.setValue(QStringLiteral("language/file"), QStringLiteral("de.txt"));
        }
        Settings settings(m_path);
        QCOMPARE(settings.importVersion(), 1);
        settings.importPeaZipConf(confWith({{QStringLiteral("lang_file"), QStringLiteral("it.txt")},
                                            {QStringLiteral("extopt7z"), QStringLiteral("3")},
                                            {QStringLiteral("forcebrowse"), QStringLiteral("0")}}),
                                  QStringLiteral("/p/conf.txt"));
        QCOMPARE(settings.languageFile(), QStringLiteral("de.txt"));
        // Version 1 keys are not imported again, even when unset.
        QCOMPARE(settings.overwritePolicy(), OverwritePolicy::Skip);
        QVERIFY(!settings.browsePackages());
        QCOMPARE(settings.importVersion(), 3);
    }

    void setValuesAreKept()
    {
        {
            QSettings raw(m_path, QSettings::IniFormat);
            raw.setValue(QStringLiteral("import/peazipConf"), QStringLiteral("/p/conf.txt"));
            raw.setValue(QStringLiteral("browse/packages"), true);
        }
        Settings settings(m_path);
        settings.importPeaZipConf(confWith({{QStringLiteral("forcebrowse"), QStringLiteral("0")}}),
                                  QStringLiteral("/p/conf.txt"));
        QVERIFY(settings.browsePackages());
    }

    void bookmarksRoundTrip()
    {
        Bookmark home;
        home.location = diskLocation(QStringLiteral("/home/u"));
        home.uses = 3;
        home.lastUsed = QDateTime(QDate(2026, 12, 9), QTime(10, 11, 12));
        home.created = QDateTime(QDate(2025, 1, 2), QTime(3, 4, 5));
        Bookmark photos;
        photos.location = archiveLocation(QStringLiteral("/home/u/a.zip"), QStringLiteral("docs/img"));
        photos.flat = true;
        photos.description = QStringLiteral("Photos");
        {
            Settings settings(m_path);
            QVERIFY(!settings.hasBookmarks());
            QVERIFY(settings.bookmarks().isEmpty());
            settings.setBookmarks({home, photos});
            settings.sync();
        }
        Settings settings(m_path);
        QVERIFY(settings.hasBookmarks());
        const QList<Bookmark> list = settings.bookmarks();
        QCOMPARE(list.size(), 2);
        QCOMPARE(list[0].location, home.location);
        QCOMPARE(list[0].uses, 3);
        QCOMPARE(list[0].lastUsed, home.lastUsed);
        QCOMPARE(list[0].created, home.created);
        QCOMPARE(list[1].location, photos.location);
        QVERIFY(list[1].flat);
        QCOMPARE(list[1].description, QStringLiteral("Photos"));
    }

    void emptyBookmarkListIsKept()
    {
        {
            Settings settings(m_path);
            settings.setBookmarks({});
            settings.sync();
        }
        // Removing every bookmark is not the same as never having any.
        QVERIFY(Settings(m_path).hasBookmarks());
    }

    void historyRoundTrip()
    {
        {
            Settings settings(m_path);
            QVERIFY(settings.saveHistory());
            QVERIFY(settings.recentArchives().isEmpty());
            settings.setRecentArchives({QStringLiteral("/a.zip"), QStringLiteral("/b.7z")});
            settings.setRecentFolders({QStringLiteral("/home/u")});
            settings.setSaveHistory(false);
            settings.sync();
        }
        Settings settings(m_path);
        QCOMPARE(settings.recentArchives(), (QStringList{"/a.zip", "/b.7z"}));
        QCOMPARE(settings.recentFolders(), QStringList{"/home/u"});
        QVERIFY(!settings.saveHistory());
    }

    // Theme, which bars show, and the window's place: the defaults, and
    // kept.
    void appearance()
    {
        {
            Settings settings(m_path);
            QCOMPARE(settings.theme(), Theme::System);
            const Layout shown = settings.layout();
            QVERIFY(shown.toolBar && shown.navigationBar && shown.sidePanel && shown.statusBar);
            QVERIFY(settings.windowGeometry().isEmpty());
            settings.setTheme(Theme::Dark);
            settings.setLayout(Layout{false, true, false, true});
            settings.setWindowGeometry(QByteArrayLiteral("geometry"));
            settings.sync();
        }
        Settings settings(m_path);
        QCOMPARE(settings.theme(), Theme::Dark);
        const Layout layout = settings.layout();
        QVERIFY(!layout.toolBar && layout.navigationBar && !layout.sidePanel && layout.statusBar);
        QCOMPARE(settings.windowGeometry(), QByteArrayLiteral("geometry"));
    }

    void importsHistory()
    {
        Settings settings(m_path);
        settings.importPeaZipConf(confWith({{QStringLiteral("srec1"), QStringLiteral("/x/a.zip")},
                                            {QStringLiteral("srec2"), QString()},
                                            {QStringLiteral("srec3"), QStringLiteral("relative.zip")},
                                            {QStringLiteral("srec4"), QStringLiteral("/x/b.7z")},
                                            {QStringLiteral("srecf1"), QStringLiteral("/x/")},
                                            {QStringLiteral("savehistory"), QStringLiteral("0")}}),
                                  QStringLiteral("/p/conf.txt"));
        QCOMPARE(settings.recentArchives(), (QStringList{"/x/a.zip", "/x/b.7z"}));
        QCOMPARE(settings.recentFolders(), QStringList{"/x"});
        QVERIFY(!settings.saveHistory());
        QCOMPARE(settings.importVersion(), 3);
    }

    void importCountsWhatItTakes()
    {
        Settings settings(m_path);
        const PeaZipConfData data = confWith({{QStringLiteral("srec1"), QStringLiteral("/x/a.zip")},
                                              {QStringLiteral("savehistory"), QStringLiteral("1")}});
        QCOMPARE(settings.importPeaZipConf(data, QStringLiteral("/p/conf.txt")), 2);
        // Imported already: nothing more is taken.
        QCOMPARE(settings.importPeaZipConf(data, QStringLiteral("/p/conf.txt")), 0);
    }

    void createChoicesRoundTrip()
    {
        {
            Settings settings(m_path);
            QCOMPARE(settings.createType(), ArchiveType::SevenZip);
            QCOMPARE(settings.createLevel(), CompressionLevel::Normal);
            QCOMPARE(settings.createMethod(), QString());
            settings.setCreateType(ArchiveType::Xz);
            settings.setCreateLevel(CompressionLevel::Store);
            settings.setCreateMethod(QStringLiteral("PPMd"));
            settings.sync();
        }
        Settings settings(m_path);
        QCOMPARE(settings.createType(), ArchiveType::Xz);
        QCOMPARE(settings.createLevel(), CompressionLevel::Store);
        QCOMPARE(settings.createMethod(), QStringLiteral("PPMd"));
    }

    // PeaZip keeps its advanced filters in conf.txt; off, recursive, empty
    // at first.
    void filtersRoundTrip()
    {
        {
            Settings settings(m_path);
            const Filters filters = settings.filters();
            QVERIFY(!filters.enabled);
            QVERIFY(filters.includeRecursive && filters.excludeRecursive);
            QVERIFY(filters.includeOnly.isEmpty() && filters.exclude.isEmpty());
            Filters changed;
            changed.enabled = true;
            changed.includeOnly = {QStringLiteral("*.txt")};
            changed.includeRecursive = false;
            changed.exclude = {QStringLiteral("*.log"), QStringLiteral("tmp")};
            settings.setFilters(changed);
            settings.sync();
        }
        Settings settings(m_path);
        const Filters filters = settings.filters();
        QVERIFY(filters.enabled);
        QCOMPARE(filters.includeOnly, QStringList{QStringLiteral("*.txt")});
        QVERIFY(!filters.includeRecursive);
        QCOMPARE(filters.exclude, (QStringList{QStringLiteral("*.log"), QStringLiteral("tmp")}));
        QVERIFY(filters.excludeRecursive);
    }

    void streamTypesAreRemembered()
    {
        {
            Settings settings(m_path);
            settings.setCreateType(ArchiveType::Brotli);
            settings.sync();
        }
        QCOMPARE(Settings(m_path).createType(), ArchiveType::Brotli);
        {
            Settings settings(m_path);
            settings.setCreateType(ArchiveType::Zpaq);
            settings.sync();
        }
        QCOMPARE(Settings(m_path).createType(), ArchiveType::Zpaq);
        {
            Settings settings(m_path);
            settings.setCreateType(ArchiveType::Upx);
            settings.sync();
        }
        QCOMPARE(Settings(m_path).createType(), ArchiveType::Upx);
    }

    void createPresetsRoundTrip()
    {
        CreatePreset fast;
        fast.name = QStringLiteral("Fast zip");
        fast.options.type = ArchiveType::Zip;
        fast.options.level = CompressionLevel::Fastest;
        fast.options.method = QStringLiteral("Deflate64");
        fast.options.zipAes = true;
        CreatePreset dvd;
        dvd.name = QStringLiteral("DVD");
        dvd.options.solid = false;
        dvd.options.encryptNames = true;
        dvd.options.volumeSize = 4480LL * 1024 * 1024;
        dvd.options.encrypt = true; // Never kept: presets have no password.
        {
            Settings settings(m_path);
            QVERIFY(settings.createPresets().isEmpty());
            settings.setCreatePresets({fast, dvd});
            settings.sync();
        }
        Settings settings(m_path);
        const QList<CreatePreset> presets = settings.createPresets();
        QCOMPARE(presets.size(), 2);
        QCOMPARE(presets[0].name, QStringLiteral("Fast zip"));
        QCOMPARE(presets[0].options.type, ArchiveType::Zip);
        QCOMPARE(presets[0].options.level, CompressionLevel::Fastest);
        QCOMPARE(presets[0].options.method, QStringLiteral("Deflate64"));
        QVERIFY(presets[0].options.zipAes);
        QCOMPARE(presets[1].options.type, ArchiveType::SevenZip);
        QVERIFY(!presets[1].options.solid);
        QVERIFY(presets[1].options.encryptNames);
        QCOMPARE(presets[1].options.volumeSize, 4480LL * 1024 * 1024);
        QVERIFY(!presets[1].options.encrypt);
        QVERIFY(!presets[1].options.zipAes); // ZipCrypto unless asked.
    }

    void isNewUntilSomethingIsSaved()
    {
        {
            Settings settings(m_path);
            QVERIFY(settings.isNew());
            settings.setOverwritePolicy(OverwritePolicy::Skip);
            QVERIFY(!settings.isNew());
            settings.sync();
        }
        QVERIFY(!Settings(m_path).isNew());
    }

    void roundTrip()
    {
        {
            Settings settings(m_path);
            settings.setLanguageFile(QStringLiteral("it.txt"));
            settings.setOverwritePolicy(OverwritePolicy::RenameExisting);
            settings.sync();
        }
        Settings settings(m_path);
        QCOMPARE(settings.languageFile(), QStringLiteral("it.txt"));
        QCOMPARE(settings.overwritePolicy(), OverwritePolicy::RenameExisting);
    }

    void importMapsOverwritePolicy_data()
    {
        QTest::addColumn<QString>("extopt7z");
        QTest::addColumn<OverwritePolicy>("expected");
        // PeaZip passes 0 to 3 to 7z as -aos, -aou, -aot, -aoa.
        QTest::newRow("0 skip") << "0" << OverwritePolicy::Skip;
        QTest::newRow("1 rename extracted") << "1" << OverwritePolicy::RenameExtracted;
        QTest::newRow("2 rename existing") << "2" << OverwritePolicy::RenameExisting;
        QTest::newRow("3 overwrite") << "3" << OverwritePolicy::Overwrite;
        // 4 asks, in PeaZip's console mode; CeaZip has nothing that asks.
        QTest::newRow("4 ask") << "4" << OverwritePolicy::Skip;
        QTest::newRow("not a number") << "x" << OverwritePolicy::Skip;
        QTest::newRow("negative") << "-1" << OverwritePolicy::Skip;
    }

    void importMapsOverwritePolicy()
    {
        QFETCH(QString, extopt7z);
        QFETCH(OverwritePolicy, expected);
        Settings settings(m_path);
        settings.importPeaZipConf(confWith({{QStringLiteral("extopt7z"), extopt7z}}),
                                  QStringLiteral("/p/conf.txt"));
        QCOMPARE(settings.overwritePolicy(), expected);
    }

    void importKeepsPolicyWhenMissing()
    {
        Settings settings(m_path);
        settings.setOverwritePolicy(OverwritePolicy::Overwrite);
        settings.importPeaZipConf(confWith({}), QStringLiteral("/p/conf.txt"));
        QCOMPARE(settings.overwritePolicy(), OverwritePolicy::Overwrite);
    }

    void importLanguage()
    {
        Settings settings(m_path);
        settings.importPeaZipConf(confWith({{QStringLiteral("lang_file"), QStringLiteral("it.txt")}}),
                                  QStringLiteral("/p/conf.txt"));
        QCOMPARE(settings.languageFile(), QStringLiteral("it.txt"));
    }

    void importIgnoresEmptyOrPathLanguage()
    {
        Settings settings(m_path);
        settings.importPeaZipConf(confWith({{QStringLiteral("lang_file"), QString()}}),
                                  QStringLiteral("/p/conf.txt"));
        QCOMPARE(settings.languageFile(), QStringLiteral("default.txt"));
        // PeaZip only stores a file name; anything with a folder is not one.
        settings.importPeaZipConf(
            confWith({{QStringLiteral("lang_file"), QStringLiteral("../../etc/passwd")}}),
            QStringLiteral("/p/conf.txt"));
        QCOMPARE(settings.languageFile(), QStringLiteral("default.txt"));
    }

    void importRecorded()
    {
        const QDateTime before = QDateTime::currentDateTimeUtc().addSecs(-1);
        {
            Settings settings(m_path);
            settings.importPeaZipConf(confWith({}), QStringLiteral("/p/conf.txt"));
            QVERIFY(settings.peazipImported());
            settings.sync();
        }
        Settings settings(m_path);
        QVERIFY(settings.peazipImported());
        QSettings raw(m_path, QSettings::IniFormat);
        QCOMPARE(raw.value(QStringLiteral("import/peazipConf")).toString(),
                 QStringLiteral("/p/conf.txt"));
        const QDateTime date =
            QDateTime::fromString(raw.value(QStringLiteral("import/date")).toString(), Qt::ISODate);
        QVERIFY(date.isValid());
        QVERIFY(date >= before);
    }

    void invalidPolicyIsSkip_data()
    {
        QTest::addColumn<QByteArray>("stored");
        QTest::newRow("out of range") << QByteArray("7");
        QTest::newRow("not a number") << QByteArray("abc");
    }

    void invalidPolicyIsSkip()
    {
        QFETCH(QByteArray, stored);
        QFile file(m_path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("[extract]\noverwritePolicy=" + stored + "\n");
        file.close();
        Settings settings(m_path);
        QCOMPARE(settings.overwritePolicy(), OverwritePolicy::Skip);
    }

    void storesPeaZipNumbers()
    {
        Settings settings(m_path);
        settings.setOverwritePolicy(OverwritePolicy::Overwrite);
        settings.sync();
        QSettings raw(m_path, QSettings::IniFormat);
        QCOMPARE(raw.value(QStringLiteral("extract/overwritePolicy")).toInt(), 3);
    }

private:
    std::unique_ptr<QTemporaryDir> m_dir;
    QString m_path;
};

QTEST_GUILESS_MAIN(TestSettings)
#include "tst_settings.moc"
