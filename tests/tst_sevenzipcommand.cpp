// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for core/backends/SevenZipCommand
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "core/backends/SevenZipCommand.h"

#include <QElapsedTimer>
#include <QTest>

using namespace ceazip::core;

class TestSevenZipCommand : public QObject
{
    Q_OBJECT

private slots:
    // The '?' for a name that is not UTF-8 matches others: they are left
    // out by name, unless selected; refused when that cannot be done.
    void lookAlikes()
    {
        QList<ArchiveEntry> entries;
        for (const char *path : {"caf\xef\xbf\xbd.txt", "cafe.txt", "cafX.txt", "sub/cafe.txt", "d\xef\xbf\xbd",
                                 "d\xef\xbf\xbd/f", "de/f", "dx", "dx/g", "a*b"}) {
            ArchiveEntry entry;
            entry.path = QString::fromUtf8(path);
            entries << entry;
        }
        const QString odd = QStringLiteral("caf\uFFFD.txt");
        QString unnamed;
        QCOMPARE(sevenZipLookAlikes({QStringLiteral("cafe.txt")}, entries, &unnamed), std::optional<QStringList>(QStringList()));
        QCOMPARE(sevenZipLookAlikes({odd}, entries, &unnamed),
                 std::optional<QStringList>(QStringList{"cafe.txt", "cafX.txt"}));
        QCOMPARE(sevenZipLookAlikes({odd, QStringLiteral("cafe.txt")}, entries, &unnamed),
                 std::optional<QStringList>(QStringList{"cafX.txt"}));
        // A folder: what is in its look-alikes goes with them.
        QCOMPARE(sevenZipLookAlikes({QStringLiteral("d\uFFFD")}, entries, &unnamed),
                 std::optional<QStringList>(QStringList{"de", "dx"}));
        // A look-alike holding something selected cannot be left out.
        QCOMPARE(sevenZipLookAlikes({QStringLiteral("d\uFFFD"), QStringLiteral("dx/g")}, entries, &unnamed),
                 std::optional<QStringList>());
        QCOMPARE(unnamed, QStringLiteral("dx"));
        // Nor one 7-Zip would read as a pattern itself.
        QCOMPARE(sevenZipLookAlikes({QStringLiteral("a\uFFFDb")}, entries, &unnamed), std::optional<QStringList>());
        QCOMPARE(unnamed, QStringLiteral("a*b"));
    }

    // Many names that are not UTF-8 selected among many entries: quick
    // (each was matched against every entry: seconds on the GUI thread).
    void lookAlikesMany()
    {
        const int count = 20000;
        QList<ArchiveEntry> entries;
        QStringList selected;
        QStringList expected;
        for (int i = 0; i < count; ++i) {
            const QString number = QString::number(i).rightJustified(5, QLatin1Char('0'));
            ArchiveEntry entry;
            entry.path = QStringLiteral("d/f\uFFFD") + number + QStringLiteral(".txt");
            entries << entry;
            selected << entry.path;
            if (i % 10 == 0) {
                entry.path = QStringLiteral("d/fX") + number + QStringLiteral(".txt");
                entries << entry;
                expected << entry.path;
            }
        }
        QString unnamed;
        QElapsedTimer timer;
        timer.start();
        const std::optional<QStringList> alike = sevenZipLookAlikes(selected, entries, &unnamed);
        const qint64 elapsed = timer.elapsed();
        QCOMPARE(alike, std::optional<QStringList>(expected));
        QVERIFY2(elapsed < 1000, qPrintable(QStringLiteral("%1 ms").arg(elapsed)));
    }

    void list()
    {
        // -spd: the archive's name is a name ("q*.7z" is not also qZ.7z).
        const QStringList expected{"l", "-slt", "-bb0", "-bsp0", "-spd", "--", "-odd name.7z"};
        QCOMPARE(sevenZipListArguments(QStringLiteral("-odd name.7z")), expected);
    }

    void test()
    {
        const QStringList expected{"t", "-bb1", "-bse1", "-bsp2", "-spd", "--", "/tmp/a.zip"};
        QCOMPARE(sevenZipTestArguments(QStringLiteral("/tmp/a.zip")), expected);
    }

    void extractDefaults()
    {
        SevenZipExtractOptions options;
        options.outputDirectory = QStringLiteral("/home/u/out");
        const QStringList expected{"x", "-aos", "-o/home/u/out", "-bb1", "-bse1", "-bsp2", "-spd", "--", "a.7z"};
        QCOMPARE(sevenZipExtractArguments(QStringLiteral("a.7z"), options), expected);
    }

    void extractWithoutPaths()
    {
        SevenZipExtractOptions options;
        options.keepPaths = false;
        QCOMPARE(sevenZipExtractArguments(QStringLiteral("a.7z"), options).first(),
                 QStringLiteral("e"));
    }

    void extractNoOutputDirectory()
    {
        const QStringList args =
            sevenZipExtractArguments(QStringLiteral("a.7z"), SevenZipExtractOptions());
        for (const QString &arg : args)
            QVERIFY2(!arg.startsWith(QStringLiteral("-o")), qPrintable(arg));
    }

    void overwritePolicy_data()
    {
        QTest::addColumn<OverwritePolicy>("policy");
        QTest::addColumn<QString>("expected");
        QTest::newRow("skip") << OverwritePolicy::Skip << "-aos";
        QTest::newRow("rename extracted") << OverwritePolicy::RenameExtracted << "-aou";
        QTest::newRow("rename existing") << OverwritePolicy::RenameExisting << "-aot";
        QTest::newRow("overwrite") << OverwritePolicy::Overwrite << "-aoa";
    }

    void overwritePolicy()
    {
        QFETCH(OverwritePolicy, policy);
        QFETCH(QString, expected);
        SevenZipExtractOptions options;
        options.overwrite = policy;
        QCOMPARE(sevenZipExtractArguments(QStringLiteral("a.7z"), options).at(1), expected);
    }

    void outputDirectoryIsCleaned_data()
    {
        QTest::addColumn<QString>("dir");
        QTest::addColumn<QString>("expected");
        QTest::newRow("trailing slash") << "/home/u/out/" << "-o/home/u/out";
        QTest::newRow("dot segments") << "/home/u/./x/../out" << "-o/home/u/out";
        QTest::newRow("root stays whole") << "/" << "-o/";
    }

    void outputDirectoryIsCleaned()
    {
        QFETCH(QString, dir);
        QFETCH(QString, expected);
        SevenZipExtractOptions options;
        options.outputDirectory = dir;
        QCOMPARE(sevenZipExtractArguments(QStringLiteral("a.7z"), options).at(2), expected);
    }

    void selectedItemsBecomeIncludeFilters()
    {
        SevenZipExtractOptions options;
        options.items = {QStringLiteral("dir"), QStringLiteral("dir two/a b.txt")};
        const QStringList args = sevenZipExtractArguments(QStringLiteral("a.7z"), options);
        const qsizetype end = args.indexOf(QStringLiteral("--"));
        QVERIFY(end > 0);
        QVERIFY(args.indexOf(QStringLiteral("-i!dir")) >= 0);
        QVERIFY(args.indexOf(QStringLiteral("-i!dir")) < end);
        QVERIFY(args.indexOf(QStringLiteral("-i!dir two/a b.txt")) >= 0);
        QVERIFY(args.indexOf(QStringLiteral("-i!dir two/a b.txt")) < end);
        QCOMPARE(args.last(), QStringLiteral("a.7z"));
        // Names are names: '*' and '?' in them match only themselves.
        QVERIFY(args.indexOf(QStringLiteral("-spd")) >= 0);
        QVERIFY(args.indexOf(QStringLiteral("-spd")) < end);
    }

    // PeaZip's advanced filters (unitadvf): include only and exclude
    // wildcards, through the subfolders by default (-ir!, -xr!). 7-Zip
    // matches no wildcard under -spd, so names are patterns then.
    void filtersWhenExtracting()
    {
        SevenZipExtractOptions options;
        options.filters.enabled = true;
        options.filters.includeOnly = {QStringLiteral("*.txt"), QString()};
        options.filters.exclude = {QStringLiteral("*.log")};
        QStringList args = sevenZipExtractArguments(QStringLiteral("a.7z"), options);
        const qsizetype end = args.indexOf(QStringLiteral("--"));
        QVERIFY(args.indexOf(QStringLiteral("-ir!*.txt")) >= 0 && args.indexOf(QStringLiteral("-ir!*.txt")) < end);
        QVERIFY(args.indexOf(QStringLiteral("-xr!*.log")) >= 0 && args.indexOf(QStringLiteral("-xr!*.log")) < end);
        QCOMPARE(args.filter(QStringLiteral("-ir!")).size(), 1); // Empty lines left out.
        QVERIFY(!args.contains(QStringLiteral("-spd")));
        options.filters.includeRecursive = false;
        options.filters.excludeRecursive = false;
        args = sevenZipExtractArguments(QStringLiteral("a.7z"), options);
        QVERIFY(args.contains(QStringLiteral("-i!*.txt")));
        QVERIFY(args.contains(QStringLiteral("-x!*.log")));
        // Turned off: none.
        options.filters.enabled = false;
        args = sevenZipExtractArguments(QStringLiteral("a.7z"), options);
        QVERIFY(!args.contains(QStringLiteral("-i!*.txt")));
        QVERIFY(!args.contains(QStringLiteral("-x!*.log")));
    }

    // Selected items: only the exclusions apply (an include would add to
    // them), and -spd is left out, so items must have no wildcards.
    void filtersWithSelectedItems()
    {
        SevenZipExtractOptions options;
        options.items = {QStringLiteral("dir")};
        options.filters.enabled = true;
        options.filters.includeOnly = {QStringLiteral("*.txt")};
        options.filters.exclude = {QStringLiteral("*.log")};
        const QStringList args = sevenZipExtractArguments(QStringLiteral("a.7z"), options);
        QVERIFY(args.contains(QStringLiteral("-i!dir")));
        QVERIFY(args.contains(QStringLiteral("-xr!*.log")));
        QVERIFY(!args.contains(QStringLiteral("-ir!*.txt")));
        QVERIFY(!args.contains(QStringLiteral("-spd")));
        QVERIFY(hasWildcards(QStringLiteral("a*b")));
        QVERIFY(hasWildcards(QStringLiteral("dir/a?")));
        QVERIFY(!hasWildcards(QStringLiteral("dir/a [b]")));
    }

    // Include-only patterns are not used with selected items: nothing
    // needs patterns, so -spd stays.
    void includeOnlyWithSelectedItemsKeepsNames()
    {
        SevenZipExtractOptions options;
        options.items = {QStringLiteral("a*b")};
        options.filters.enabled = true;
        options.filters.includeOnly = {QStringLiteral("*.txt")};
        const QStringList args = sevenZipExtractArguments(QStringLiteral("a.7z"), options);
        QVERIFY(args.contains(QStringLiteral("-spd")));
        QVERIFY(!sevenZipReadsPatterns(args));
        options.filters.exclude = {QStringLiteral("*.log")};
        QVERIFY(sevenZipReadsPatterns(sevenZipExtractArguments(QStringLiteral("a.7z"), options)));
    }

    void passwordInput()
    {
        QCOMPARE(sevenZipPasswordInput(QStringLiteral("secret")), QByteArray("secret\n"));
        QCOMPARE(sevenZipPasswordInput(QString()), QByteArray("default\n"));
        QCOMPARE(sevenZipPasswordInput(QStringLiteral("pässwörd")),
                 QStringLiteral("pässwörd\n").toUtf8());
    }

    void wrongPassword()
    {
        QVERIFY(sevenZipOutputReportsWrongPassword(
            QStringLiteral("ERROR: a.7z : Cannot open encrypted archive. Wrong password?")));
        QVERIFY(sevenZipOutputReportsWrongPassword(
            QStringLiteral("ERROR: Wrong password : dir/a.txt")));
        QVERIFY(!sevenZipOutputReportsWrongPassword(
            QStringLiteral("ERROR: a.txt : Cannot open the file as archive")));
    }
};

QTEST_GUILESS_MAIN(TestSevenZipCommand)
#include "tst_sevenzipcommand.moc"
