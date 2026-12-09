// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for app/Startup
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "app/PeaZipTranslator.h"
#include "app/Startup.h"

#include "core/Bookmarks.h"
#include "core/Location.h"
#include "core/PeaZipConfSchema.h"
#include "core/Settings.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QSettings>
#include <QTest>

#include <unistd.h>

using namespace ceazip;

namespace {

const QString kFirst = QStringLiteral(CEAZIP_TEST_DATA_DIR "/lang/first");
const QString kSecond = QStringLiteral(CEAZIP_TEST_DATA_DIR "/lang/second");

// The start of a PeaZip conf.txt: the theme block and the language.
void writePeaZipConf(const QString &path, const QString &language)
{
    QStringList lines;
    for (std::size_t i = 0; i < core::peazipConfThemeNames().size(); ++i)
        lines << QStringLiteral("x");
    lines << QStringLiteral("[language]") << language;
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        qFatal("cannot write %s", qPrintable(path));
    file.write(lines.join(QLatin1Char('\n')).toUtf8() + '\n');
}

} // namespace

class TestStartup : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        m_dir = std::make_unique<QTemporaryDir>();
        QVERIFY(m_dir->isValid());
        m_settingsPath = m_dir->filePath(QStringLiteral("CeaZip.conf"));
        m_confPath = m_dir->filePath(QStringLiteral("conf.txt"));
    }

    void importsOnce()
    {
        writePeaZipConf(m_confPath, QStringLiteral("it.txt"));
        core::Settings settings(m_settingsPath);
        QVERIFY(app::importPeaZipSettings(settings, m_confPath));
        QCOMPARE(settings.languageFile(), QStringLiteral("it.txt"));
        QVERIFY(settings.peazipImported());

        // A later change in PeaZip is not imported again.
        writePeaZipConf(m_confPath, QStringLiteral("fr.txt"));
        QVERIFY(!app::importPeaZipSettings(settings, m_confPath));
        QCOMPARE(settings.languageFile(), QStringLiteral("it.txt"));
    }

    void existingValuesAreKept()
    {
        // Settings saved before PeaZip was found: the import runs, but keeps
        // what is set. This conf has nothing else, so nothing is reported.
        writePeaZipConf(m_confPath, QStringLiteral("it.txt"));
        core::Settings settings(m_settingsPath);
        settings.setLanguageFile(QStringLiteral("de.txt"));
        QVERIFY(!app::importPeaZipSettings(settings, m_confPath));
        QCOMPARE(settings.languageFile(), QStringLiteral("de.txt"));
        QCOMPARE(settings.importVersion(), core::Settings::kImportVersion);
    }

    void currentVersionImportsNothing()
    {
        writePeaZipConf(m_confPath, QStringLiteral("it.txt"));
        core::Settings settings(m_settingsPath);
        QVERIFY(app::importPeaZipSettings(settings, m_confPath));
        settings.setLanguageFile(QStringLiteral("de.txt"));
        QVERIFY(!app::importPeaZipSettings(settings, m_confPath));
        QCOMPARE(settings.languageFile(), QStringLiteral("de.txt"));
    }

    void importsBookmarksBesideConf()
    {
        writePeaZipConf(m_confPath, QStringLiteral("default.txt"));
        QVERIFY(QFile::copy(QStringLiteral(CEAZIP_TEST_DATA_DIR "/peazip/bookmarks.txt"),
                            m_dir->filePath(QStringLiteral("bookmarks.txt"))));
        core::Settings settings(m_settingsPath);
        QVERIFY(app::importPeaZipSettings(settings, m_confPath));
        QVERIFY(settings.hasBookmarks());
        // The fixture's paths do not exist here: the folder without a
        // trailing '/' and the PDF are neither folders nor archives.
        QList<core::Location> places;
        for (const core::Bookmark &bookmark : settings.bookmarks())
            places << bookmark.location;
        QCOMPARE(places, (QList<core::Location>{
                             core::diskLocation(QStringLiteral("/home/u")),
                             core::archiveLocation(QStringLiteral("/home/u/a.zip"), QStringLiteral("docs/img")),
                             core::archiveLocation(QStringLiteral("/home/u/b.7z")),
                             core::archiveLocation(QStringLiteral("/home/u/c.tar"))}));
    }

    void upgradeImportsBookmarksOnce()
    {
        writePeaZipConf(m_confPath, QStringLiteral("default.txt"));
        QVERIFY(QFile::copy(QStringLiteral(CEAZIP_TEST_DATA_DIR "/peazip/bookmarks.txt"),
                            m_dir->filePath(QStringLiteral("bookmarks.txt"))));
        {
            // A CeaZip that imported with version 2.
            QSettings old(m_settingsPath, QSettings::IniFormat);
            old.setValue(QStringLiteral("import/version"), 2);
        }
        {
            core::Settings settings(m_settingsPath);
            QCOMPARE(settings.importVersion(), 2);
            QVERIFY(app::importPeaZipSettings(settings, m_confPath));
            QCOMPARE(settings.bookmarks().size(), 4);
            QCOMPARE(settings.importVersion(), 3);
            settings.setBookmarks({});
            settings.sync();
        }
        core::Settings settings(m_settingsPath);
        app::importPeaZipSettings(settings, m_confPath);
        QVERIFY(settings.bookmarks().isEmpty());
    }

    void ownBookmarksAreKept()
    {
        writePeaZipConf(m_confPath, QStringLiteral("default.txt"));
        QVERIFY(QFile::copy(QStringLiteral(CEAZIP_TEST_DATA_DIR "/peazip/bookmarks.txt"),
                            m_dir->filePath(QStringLiteral("bookmarks.txt"))));
        core::Settings settings(m_settingsPath);
        settings.setBookmarks({});
        QVERIFY(app::importPeaZipSettings(settings, m_confPath));
        QVERIFY(settings.bookmarks().isEmpty());
    }

    void upgradeWithNothingNewReportsNothing()
    {
        writePeaZipConf(m_confPath, QStringLiteral("default.txt"));
        {
            core::Settings settings(m_settingsPath);
            QVERIFY(app::importPeaZipSettings(settings, m_confPath));
            settings.setBookmarks({});
            settings.sync();
        }
        {
            // As if imported by an older CeaZip that knew fewer settings.
            QSettings old(m_settingsPath, QSettings::IniFormat);
            old.setValue(QStringLiteral("import/version"), 2);
        }
        core::Settings settings(m_settingsPath);
        QVERIFY(!app::importPeaZipSettings(settings, m_confPath));
        QCOMPARE(settings.importVersion(), core::Settings::kImportVersion);
    }

    void unreadableBookmarksAreImportedLater()
    {
        if (::geteuid() == 0)
            QSKIP("root can read any file");
        writePeaZipConf(m_confPath, QStringLiteral("default.txt"));
        const QString bookmarks = m_dir->filePath(QStringLiteral("bookmarks.txt"));
        QVERIFY(QFile::copy(QStringLiteral(CEAZIP_TEST_DATA_DIR "/peazip/bookmarks.txt"), bookmarks));
        QVERIFY(QFile::setPermissions(bookmarks, QFileDevice::Permissions()));
        {
            core::Settings settings(m_settingsPath);
            app::importPeaZipSettings(settings, m_confPath);
            QVERIFY(!settings.hasBookmarks());
        }
        QVERIFY(QFile::setPermissions(bookmarks, QFileDevice::ReadOwner | QFileDevice::WriteOwner));
        {
            QSettings old(m_settingsPath, QSettings::IniFormat);
            old.setValue(QStringLiteral("import/version"), 2);
        }
        core::Settings settings(m_settingsPath);
        QVERIFY(app::importPeaZipSettings(settings, m_confPath));
        QCOMPARE(settings.bookmarks().size(), 4);
    }

    void defaultBookmarks()
    {
        const QString home = m_dir->filePath(QStringLiteral("home"));
        QVERIFY(QDir().mkpath(home + QStringLiteral("/Documents")));
        core::Settings settings(m_settingsPath);
        app::ensureDefaultBookmarks(settings, home,
                                    {home + QStringLiteral("/Documents"), home + QStringLiteral("/Missing"),
                                     home});
        QList<core::Location> places;
        for (const core::Bookmark &bookmark : settings.bookmarks())
            places << bookmark.location;
        QCOMPARE(places, (QList<core::Location>{core::diskLocation(home),
                                                core::diskLocation(home + QStringLiteral("/Documents"))}));
        // Never again once there is a list, even an emptied one.
        settings.setBookmarks({});
        app::ensureDefaultBookmarks(settings, home, {});
        QVERIFY(settings.bookmarks().isEmpty());
    }

    void noConfNoImport()
    {
        core::Settings settings(m_settingsPath);
        QVERIFY(!app::importPeaZipSettings(settings, QString()));
        QVERIFY(!settings.peazipImported());
    }

    void unreadableConfNoImport()
    {
        core::Settings settings(m_settingsPath);
        QVERIFY(!app::importPeaZipSettings(settings, m_dir->filePath(QStringLiteral("none.txt"))));
        QVERIFY(!settings.peazipImported());
    }

    void englishNeedsNoTranslator()
    {
        QVERIFY(!app::translatorFor(QStringLiteral("default.txt"), {kFirst}));
    }

    void findsLanguageInFolders()
    {
        const auto translator =
            app::translatorFor(QStringLiteral("xx.txt"), {QStringLiteral("/nonexistent"), kFirst});
        QVERIFY(translator);
        QCOMPARE(translator->translate("x", "Good"), QStringLiteral("Goodish"));
    }

    void firstFolderWins()
    {
        // second/xx.txt is a different language with the same file name.
        const auto translator = app::translatorFor(QStringLiteral("xx.txt"), {kFirst, kSecond});
        QVERIFY(translator);
        QCOMPARE(translator->translate("x", "Good"), QStringLiteral("Goodish"));
    }

    void missingLanguageFallsBackToEnglish()
    {
        QVERIFY(!app::translatorFor(QStringLiteral("zz.txt"), {kFirst, kSecond}));
        QVERIFY(!app::translatorFor(QStringLiteral("bad.txt"), {kSecond}));
    }

    void startTarget_data()
    {
        QTest::addColumn<QStringList>("arguments");
        QTest::addColumn<QString>("archive"); // relative to the test folder
        QTest::addColumn<QString>("folder");  // inside the archive, or relative to the test folder
        QTest::addColumn<QString>("selected");
        QTest::addColumn<bool>("message");

        QTest::newRow("nothing: home") << QStringList() << "" << "<home>" << "" << false;
        QTest::newRow("folder") << QStringList{"<dir>/sub"} << "" << "sub" << "" << false;
        QTest::newRow("archive") << QStringList{"<dir>/a.zip"} << "a.zip" << "" << "" << false;
        QTest::newRow("plain file") << QStringList{"<dir>/notes.txt"} << "" << "" << "notes.txt"
                                    << false;
        QTest::newRow("relative") << QStringList{"sub"} << "" << "sub" << "" << false;
        QTest::newRow("missing: home") << QStringList{"<dir>/missing"} << "" << "<home>" << ""
                                       << true;
    }

    void startTarget()
    {
        QFETCH(QStringList, arguments);
        QFETCH(QString, archive);
        QFETCH(QString, folder);
        QFETCH(QString, selected);
        QFETCH(bool, message);

        const QString dir = m_dir->path();
        QVERIFY(QDir().mkpath(dir + QStringLiteral("/sub")));
        for (const char *name : {"/a.zip", "/notes.txt"}) {
            QFile file(dir + QLatin1String(name));
            QVERIFY(file.open(QIODevice::WriteOnly));
        }
        for (QString &argument : arguments)
            argument.replace(QStringLiteral("<dir>"), dir);
        const QString savedCurrent = QDir::currentPath();
        QDir::setCurrent(dir);
        core::Settings settings(m_settingsPath);
        QString shown;
        const core::Target target = app::startTarget(arguments, settings, &shown);
        QDir::setCurrent(savedCurrent);

        const core::Location expected = !archive.isEmpty()
            ? core::archiveLocation(dir + QLatin1Char('/') + archive, folder)
            : folder == QStringLiteral("<home>")
                ? core::diskLocation(QDir::homePath())
                : core::diskLocation(folder.isEmpty() ? dir : dir + QLatin1Char('/') + folder);
        QCOMPARE(target.location, expected);
        QCOMPARE(target.selected, selected);
        QCOMPARE(!shown.isEmpty(), message);
    }

private:
    std::unique_ptr<QTemporaryDir> m_dir;
    QString m_settingsPath;
    QString m_confPath;
};

QTEST_GUILESS_MAIN(TestStartup)
#include "tst_startup.moc"
