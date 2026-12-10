// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for zpaq commands and listings (core/backends/ZpaqCommand)
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "core/backends/ZpaqCommand.h"

#include <QFile>
#include <QTemporaryDir>
#include <QTest>

using namespace ceazip::core;

Q_DECLARE_METATYPE(ceazip::core::CompressionLevel)

class TestZpaqCommand : public QObject
{
    Q_OBJECT

private slots:
    void listAndTest()
    {
        QCOMPARE(zpaqListArguments(QStringLiteral("/h/a b.zpaq")),
                 (QStringList{"l", "/h/a b.zpaq"}));
        QCOMPARE(zpaqTestArguments(QStringLiteral("/h/a.zpaq"), 0),
                 (QStringList{"x", "/h/a.zpaq", "-test"}));
        // The version listed, not one added since.
        QCOMPARE(zpaqTestArguments(QStringLiteral("/h/a.zpaq"), 3),
                 (QStringList{"x", "/h/a.zpaq", "-until", "3", "-test"}));
    }

    void extractAll()
    {
        QCOMPARE(zpaqExtractArguments(QStringLiteral("/h/a.zpaq"), QStringLiteral("/o/x"), {}, 0),
                 (QStringList{"x", "/h/a.zpaq", "-to", "/o/x"}));
        QCOMPARE(zpaqExtractArguments(QStringLiteral("/h/a.zpaq"), QStringLiteral("/o/x"), {}, 2),
                 (QStringList{"x", "/h/a.zpaq", "-until", "2", "-to", "/o/x"}));
    }

    void extractSelected()
    {
        // Each item renamed to its place under the folder; stored absolute
        // names land without their leading "/", as when extracting all.
        // Folders lose their trailing "/": zpaq swaps one name's start for
        // the other's, and "src/sub/" to "/o/src/sub" makes "/o/src/subb.txt".
        QCOMPARE(zpaqExtractArguments(QStringLiteral("/h/a.zpaq"), QStringLiteral("/o"),
                                      {QStringLiteral("src/sub/"), QStringLiteral("/t/b.txt")}, 0),
                 (QStringList{"x", "/h/a.zpaq", "src/sub", "/t/b.txt", "-to", "/o/src/sub",
                              "/o/t/b.txt"}));
    }

    void selectionFindsStoredNames()
    {
        QList<ArchiveEntry> entries;
        for (const char *path : {"/t/src/", "/t/src/a.txt", "b.txt", "-c"}) {
            ArchiveEntry entry;
            entry.path = QString::fromLatin1(path);
            entries << entry;
        }
        // "t" is a folder the archive does not record, shown without the
        // leading "/" its files have.
        QCOMPARE(zpaqSelection({QStringLiteral("t"), QStringLiteral("t/src/a.txt"),
                                QStringLiteral("b.txt")},
                               entries),
                 (QStringList{"/t", "/t/src/a.txt", "b.txt"}));
        // A name zpaq would read as an option is not passed: "./-c" names
        // something else.
        // Nothing at all then, so the item is not left out unnoticed.
        QCOMPARE(zpaqSelection({QStringLiteral("-c")}, entries), QStringList{});
        QCOMPARE(zpaqSelection({QStringLiteral("b.txt"), QStringLiteral("-c")}, entries),
                 QStringList{});
        QCOMPARE(zpaqSelection({QStringLiteral("gone")}, entries), QStringList{});
        // zpaq matches * and ? in names it is given, and writes what only
        // the pattern matched at its stored path, outside the folder.
        ArchiveEntry star;
        star.path = QStringLiteral("a*b");
        QCOMPARE(zpaqSelection({QStringLiteral("a*b")}, {star}), QStringList{});
        star.path = QStringLiteral("a?b");
        QCOMPARE(zpaqSelection({QStringLiteral("a?b")}, {star}), QStringList{});
        // Listed folders keep the name they are stored under.
        QCOMPARE(zpaqSelection({QStringLiteral("/t/src/")}, entries), QStringList{"/t/src/"});
    }

    void add()
    {
        const QStringList args =
            zpaqAddArguments(QStringLiteral("/o/a.zpaq"),
                             {QStringLiteral("/h/src"), QStringLiteral("/h/b c.txt")},
                             CompressionLevel::Normal);
        QCOMPARE(args, (QStringList{"a", "/o/a.zpaq", "/h/src", "/h/b c.txt", "-to", "src",
                                    "b c.txt", "-method", "3"}));
    }

    void addNamesStartingWithDash()
    {
        const QStringList args = zpaqAddArguments(
            QStringLiteral("/o/a.zpaq"), {QStringLiteral("/h/-x")}, CompressionLevel::Normal);
        QCOMPARE(args.mid(3, 2), (QStringList{"-to", "./-x"}));
    }

    void addFollowsSelectedLinks()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QFile file(dir.filePath(QStringLiteral("real.txt")));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.close();
        QVERIFY(QFile::link(dir.filePath(QStringLiteral("real.txt")),
                            dir.filePath(QStringLiteral("link"))));
        // zpaq skips links: the selected one is stored as what it names,
        // under its own name.
        const QStringList args = zpaqAddArguments(QStringLiteral("/o/a.zpaq"),
                                                  {dir.filePath(QStringLiteral("link"))},
                                                  CompressionLevel::Normal);
        QCOMPARE(args.mid(2, 3),
                 (QStringList{QFileInfo(dir.filePath(QStringLiteral("real.txt"))).canonicalFilePath(),
                              "-to", "link"}));
    }

    void levels_data()
    {
        QTest::addColumn<CompressionLevel>("level");
        QTest::addColumn<QString>("method");
        QTest::newRow("store") << CompressionLevel::Store << "0";
        QTest::newRow("fastest") << CompressionLevel::Fastest << "1";
        QTest::newRow("fast") << CompressionLevel::Fast << "2";
        QTest::newRow("normal") << CompressionLevel::Normal << "3";
        QTest::newRow("maximum") << CompressionLevel::Maximum << "4";
        QTest::newRow("ultra") << CompressionLevel::Ultra << "5";
    }

    void levels()
    {
        QFETCH(CompressionLevel, level);
        QFETCH(QString, method);
        const QStringList args =
            zpaqAddArguments(QStringLiteral("/o/a.zpaq"), {QStringLiteral("/h/x")}, level);
        QCOMPARE(args.last(), method);
    }

    void parsesListing()
    {
        const QString output =
            "zpaq v7.15 journaling archiver, compiled Sep 28 2026\n"
            "a.zpaq: 1 versions, 4 files, 2 fragments, 0.001163 MB\n"
            "\n"
            "- 2026-12-10 04:13:22            2  0644 b c.txt\n"
            "- 2026-12-10 04:11:33           12 d0755 src/\n"
            "- 2026-12-10 04:11:33 123456789012345  0644 src/big\n"
            "- 2026-12-10 04:11:33            6       /abs/plain\n"
            "\n"
            "0.000012 MB of 0.000012 MB (4 files) shown\n"
            "0.001 seconds (all OK)\n";
        // zpaq ends with its time on standard error.
        const ArchiveListing listing =
            zpaqListingFromRun(output, QStringLiteral("0.001 seconds (all OK)\n"));
        QCOMPARE(listing.errors, QStringList{});
        QVERIFY(listing.valid);
        QCOMPARE(listing.type, QStringLiteral("zpaq"));
        QCOMPARE(listing.entries.size(), 4);

        const ArchiveEntry &file = listing.entries.at(0);
        QCOMPARE(file.path, QStringLiteral("b c.txt"));
        QCOMPARE(file.name, QStringLiteral("b c.txt"));
        QCOMPARE(file.extension, QStringLiteral(".txt"));
        QVERIFY(!file.isFolder);
        QCOMPARE(file.size, std::optional<quint64>(2));
        QCOMPARE(file.modified, QStringLiteral("2026-12-10 04:13:22"));
        QCOMPARE(file.attributes, QStringLiteral("0644"));

        const ArchiveEntry &folder = listing.entries.at(1);
        QCOMPARE(folder.path, QStringLiteral("src/"));
        QCOMPARE(folder.name, QStringLiteral("src"));
        QVERIFY(folder.isFolder);
        QVERIFY(folder.extension.isEmpty());
        // zpaq prints a folder's own size, not its contents'.
        QVERIFY(!folder.size);
        QCOMPARE(folder.attributes, QStringLiteral("d0755"));

        QCOMPARE(listing.entries.at(2).size, std::optional<quint64>(123456789012345ULL));
        QCOMPARE(listing.entries.at(3).path, QStringLiteral("/abs/plain"));
        QVERIFY(listing.entries.at(3).attributes.isEmpty());

        QCOMPARE(listing.version, 1);
        QCOMPARE(listing.fileCount, 3);
        QCOMPARE(listing.folderCount, 1);
        QCOMPARE(listing.totalSize, 2ULL + 123456789012345ULL + 6ULL);
    }

    void namesWithLineBreaksAreRefused()
    {
        // zpaq prints names as they are: a line break in one makes lines
        // that are not items, or that look like items and hide "/../".
        const QString head = QStringLiteral(
            "zpaq v7.15 journaling archiver\n"
            "a.zpaq: 1 versions, 2 files, 2 fragments, 0.001 MB\n\n");
        const QString tail = QStringLiteral("\n0.000012 MB of 0.000012 MB (2 files) shown\n"
                                            "  -> 0.000012 MB (2 refs to 2 of 2 frags) after dedupe\n"
                                            "  -> 0.001163 MB compressed.\n");
        const ArchiveListing hidden = zpaqListingFromRun(
            head + QStringLiteral("- 2026-12-10 04:11:33            6  0644 x\n/../../evil\n") + tail,
            QString());
        QVERIFY(!hidden.valid);
        QVERIFY(!hidden.errors.isEmpty());
        const ArchiveListing forged = zpaqListingFromRun(
            head + QStringLiteral("- 2026-12-10 04:11:33            6  0644 x\n"
                                  "- 2026-12-10 04:11:33 1 /../x y\n") + tail,
            QString());
        QVERIFY(!forged.valid);
        // The lines zpaq ends with are not names.
        QVERIFY(zpaqListingFromRun(
                    head + QStringLiteral("- 2026-12-10 04:11:33            6  0644 x\n") + tail,
                    QString())
                    .valid);
    }

    void archiveNamedLikeAnError()
    {
        const ArchiveListing listing = zpaqListingFromRun(
            "zpaq v7.15 journaling archiver\n"
            "/h/zpaq error.zpaq: 2 versions, 0 files, 0 fragments, 0.000000 MB\n",
            QString());
        QVERIFY(listing.valid);
        QCOMPARE(listing.version, 2);
    }

    void emptyArchiveIsValid()
    {
        const ArchiveListing listing = zpaqListingFromRun(
            "zpaq v7.15 journaling archiver\n"
            "e.zpaq: 0 versions, 0 files, 0 fragments, 0.000000 MB\n"
            "0.000 seconds (all OK)\n",
            QString());
        QVERIFY(listing.valid);
        QVERIFY(listing.entries.isEmpty());
    }

    void errorsMakeItInvalid()
    {
        // zpaq says the same of an encrypted archive and of a file that is
        // not one.
        const ArchiveListing listing = zpaqListingFromRun(
            "zpaq v7.15 journaling archiver\n"
            "bad.zpaq: zpaq error: password incorrect\n"
            "0.000 seconds (with errors)\n",
            QString());
        QVERIFY(!listing.valid);
        QCOMPARE(listing.errors, QStringList{"bad.zpaq: zpaq error: password incorrect"});

        const ArchiveListing missing =
            zpaqListingFromRun("zpaq v7.15 journaling archiver\nzpaq error: m.zpaq\n",
                               "m.zpaq: No such file or directory\n"
                               "0.000 seconds (with errors)\n");
        QVERIFY(!missing.valid);
        QCOMPARE(missing.errors,
                 (QStringList{"m.zpaq: No such file or directory", "zpaq error: m.zpaq"}));
    }

    void unsafePaths()
    {
        QList<ArchiveEntry> entries;
        for (const char *path : {"a/b", "/abs/c", "../up", "a/../../b", "a/..", "..x/y", "a/x.."}) {
            ArchiveEntry entry;
            entry.path = QString::fromLatin1(path);
            entries << entry;
        }
        // zpaq writes "../" names outside the folder it extracts to.
        QCOMPARE(unsafeZpaqPaths(entries), (QStringList{"../up", "a/../../b", "a/.."}));
    }

    void namesZpaqReadsAsParts()
    {
        QVERIFY(!zpaqNameProblem(QStringLiteral("/h/a b.zpaq")));
        QVERIFY(zpaqNameProblem(QStringLiteral("/h/a*.zpaq")));
        QVERIFY(zpaqNameProblem(QStringLiteral("/h/a?.zpaq")));
    }
};

QTEST_GUILESS_MAIN(TestZpaqCommand)
#include "tst_zpaqcommand.moc"
