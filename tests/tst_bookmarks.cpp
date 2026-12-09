// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for core/Bookmarks and core/History
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "core/Bookmarks.h"
#include "core/FileTypes.h"
#include "core/History.h"

#include <QTest>

using namespace ceazip::core;

namespace {

const QString kData = QStringLiteral(CEAZIP_TEST_DATA_DIR "/peazip/");

PathKind fakeProbe(const QString &path)
{
    if (path == QStringLiteral("/home/u/plain"))
        return PathKind::Folder;
    if (path.endsWith(QStringLiteral(".zip")) || path.endsWith(QStringLiteral(".7z"))
        || path.endsWith(QStringLiteral(".tar")) || path.endsWith(QStringLiteral(".pdf")))
        return PathKind::File;
    return PathKind::Missing;
}

bool browse(const QString &path)
{
    return canBrowse(path, true);
}

QDateTime localTime(const char *text)
{
    return QDateTime::fromString(QLatin1String(text), QStringLiteral("yyyy-MM-dd hh:mm:ss"));
}

} // namespace

class TestBookmarks : public QObject
{
    Q_OBJECT

private slots:
    void parsesPeaZipBookmarks()
    {
        const QList<Bookmark> list = readPeaZipBookmarks(kData + "bookmarks.txt", fakeProbe, browse).value();
        QCOMPARE(list.size(), 5);

        QCOMPARE(list[0].location, diskLocation("/home/u"));
        QVERIFY(!list[0].flat);
        QCOMPARE(list[0].uses, 2);
        QCOMPARE(list[0].lastUsed, localTime("2026-04-13 12:06:17"));
        QCOMPARE(list[0].created, localTime("2025-11-18 10:44:25"));

        QCOMPARE(list[1].location, archiveLocation("/home/u/a.zip", "docs/img"));
        QVERIFY(list[1].flat);
        QCOMPARE(list[1].description, QStringLiteral("Photos"));
        QCOMPARE(list[1].uses, 5);

        // Search results view browses; empty counts and dates stay empty.
        QCOMPARE(list[2].location, archiveLocation("/home/u/b.7z"));
        QVERIFY(!list[2].flat);
        QCOMPARE(list[2].uses, 0);
        QVERIFY(!list[2].lastUsed.isValid());

        // A filter with other wildcards is the root; an old text view browses.
        QCOMPARE(list[3].location, archiveLocation("/home/u/c.tar"));
        QVERIFY(!list[3].flat);

        // No trailing '/', but the disk says it is a folder.
        QCOMPARE(list[4].location, diskLocation("/home/u/plain"));
        // A file that is no archive (PeaZip bookmarks selected files) is
        // skipped: CeaZip bookmarks places.
    }

    void byteOrderMarkBeforeFlatBookmark()
    {
        // PeaZip writes a BOM right before the first record's view line.
        const QByteArray text = "\xef\xbb\xbf" "1\n/home/u/a.zip\n*\n\n\n\n\n\n";
        const QList<Bookmark> list = parsePeaZipBookmarks(QString::fromUtf8(text), fakeProbe, browse);
        QCOMPARE(list.size(), 1);
        QVERIFY(list[0].flat);
    }

    void emptyList()
    {
        QVERIFY(readPeaZipBookmarks(kData + "bookmarks-empty.txt", fakeProbe, browse)->isEmpty());
        QVERIFY(!readPeaZipBookmarks(kData + "missing.txt", fakeProbe, browse));
        QVERIFY(parsePeaZipBookmarks(QString(), fakeProbe, browse).isEmpty());
    }

    void shortRecordAtEnd()
    {
        const QList<Bookmark> list = readPeaZipBookmarks(kData + "bookmarks-short.txt", fakeProbe, browse).value();
        QCOMPARE(list.size(), 1);
        QCOMPARE(list[0].location, diskLocation("/home/u/docs"));
        QCOMPARE(list[0].uses, 0);
    }

    void names_data()
    {
        QTest::addColumn<QString>("archive");
        QTest::addColumn<QString>("folder");
        QTest::addColumn<QString>("name");
        QTest::newRow("folder") << "" << "/home/u/docs" << "docs";
        QTest::newRow("root") << "" << "/" << "/";
        QTest::newRow("archive root") << "/home/u/a.zip" << "" << "a.zip";
        QTest::newRow("archive folder") << "/home/u/a.zip" << "x/img" << "img";
    }

    void names()
    {
        QFETCH(QString, archive);
        QFETCH(QString, folder);
        QFETCH(QString, name);
        Bookmark bookmark;
        bookmark.location = archive.isEmpty() ? diskLocation(folder) : archiveLocation(archive, folder);
        QCOMPARE(bookmarkName(bookmark), name);
    }

    void addKeepsOneBookmarkPerPlace()
    {
        QList<Bookmark> list;
        Bookmark home;
        home.location = diskLocation("/home/u");
        QVERIFY(addBookmark(list, home, localTime("2026-12-09 10:00:00")));
        QCOMPARE(list.size(), 1);
        QCOMPARE(list[0].created, localTime("2026-12-09 10:00:00"));
        QVERIFY(!addBookmark(list, home, localTime("2026-12-09 11:00:00")));
        QCOMPARE(list.size(), 1);
        // The same place in flat view is the same bookmark.
        home.flat = true;
        QVERIFY(!addBookmark(list, home, localTime("2026-12-09 11:00:00")));
    }

    void recordUseCountsAndDates()
    {
        QList<Bookmark> list(1);
        list[0].location = diskLocation("/home/u");
        recordUse(list[0], localTime("2026-12-09 12:00:00"));
        recordUse(list[0], localTime("2026-12-09 13:00:00"));
        QCOMPARE(list[0].uses, 2);
        QCOMPARE(list[0].lastUsed, localTime("2026-12-09 13:00:00"));
    }

    void recentLists()
    {
        QStringList list;
        list = withRecent(list, "/a");
        list = withRecent(list, "/b");
        QCOMPARE(list, (QStringList{"/b", "/a"}));
        // Again: moves to the front, no duplicate.
        list = withRecent(list, "/a");
        QCOMPARE(list, (QStringList{"/a", "/b"}));
        list = withRecent(list, QString());
        QCOMPARE(list, (QStringList{"/a", "/b"}));
        for (int i = 0; i < 10; ++i)
            list = withRecent(list, QStringLiteral("/f%1").arg(i));
        QCOMPARE(list.size(), kRecentMax);
        QCOMPARE(kRecentMax, 8);
        QCOMPARE(list.first(), QStringLiteral("/f9"));
        QCOMPARE(withRecent({"/a", "/b", "/c"}, "/d", 2), (QStringList{"/d", "/a"}));
    }
};

QTEST_GUILESS_MAIN(TestBookmarks)
#include "tst_bookmarks.moc"
