// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for zstd and brotli commands (core/backends/StreamCommand)
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "core/backends/StreamCommand.h"
#include "core/backends/UpxCommand.h"
#include "core/backends/ZpaqCommand.h"

#include <QSet>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTest>

using namespace ceazip::core;

Q_DECLARE_METATYPE(ceazip::core::CompressionLevel)

class TestStreamCommand : public QObject
{
    Q_OBJECT

private slots:
    void zstdCompress()
    {
        QCOMPARE(streamCompressArguments(StreamTool::Zstd, QStringLiteral("/h/a b"),
                                         QStringLiteral("/h/a b.zst"), CompressionLevel::Normal),
                 (QStringList{"-T0", "-q", "-3", "-o", "/h/a b.zst", "--", "/h/a b"}));
    }

    void zstdLevels_data()
    {
        QTest::addColumn<CompressionLevel>("level");
        QTest::addColumn<QStringList>("switches");
        // PeaZip's levels for Zstd (setarchivecomplevel); no level stores.
        QTest::newRow("store") << CompressionLevel::Store << QStringList{"-1"};
        QTest::newRow("fastest") << CompressionLevel::Fastest << QStringList{"-1"};
        QTest::newRow("fast") << CompressionLevel::Fast << QStringList{"-2"};
        QTest::newRow("normal") << CompressionLevel::Normal << QStringList{"-3"};
        QTest::newRow("maximum") << CompressionLevel::Maximum << QStringList{"-11"};
        QTest::newRow("ultra") << CompressionLevel::Ultra << QStringList{"--ultra", "-22"};
    }

    void zstdLevels()
    {
        QFETCH(CompressionLevel, level);
        QFETCH(QStringList, switches);
        const QStringList args = streamCompressArguments(StreamTool::Zstd, QStringLiteral("i"),
                                                         QStringLiteral("o"), level);
        QCOMPARE(args.mid(2, switches.size()), switches);
    }

    void brotliCompress()
    {
        QCOMPARE(streamCompressArguments(StreamTool::Brotli, QStringLiteral("/h/x"),
                                         QStringLiteral("/h/x.br"), CompressionLevel::Ultra),
                 (QStringList{"-q", "11", "-o", "/h/x.br", "--", "/h/x"}));
        QCOMPARE(streamCompressArguments(StreamTool::Brotli, QStringLiteral("i"), QStringLiteral("o"),
                                         CompressionLevel::Fast)
                     .mid(0, 2),
                 (QStringList{"-q", "1"}));
    }

    void longWindow()
    {
        QCOMPARE(streamCompressArguments(StreamTool::Zstd, QStringLiteral("/h/a"), QStringLiteral("/h/a.zst"),
                                         CompressionLevel::Ultra, true),
                 (QStringList{"-T0", "-q", "--ultra", "-22", "--long=31", "-o", "/h/a.zst", "--", "/h/a"}));
        QVERIFY(!streamCompressArguments(StreamTool::Brotli, QStringLiteral("a"), QStringLiteral("b"),
                                         CompressionLevel::Normal, true)
                     .contains(QStringLiteral("--long=31")));
    }

    void tarBeforeStages()
    {
        SevenZipAddOptions options;
        options.type = ArchiveType::SevenZip;
        options.tarBefore = true;
        options.encrypt = true;
        options.volumeSize = 1000;
        options.filters.enabled = true;
        options.filters.exclude = {QStringLiteral("*.tar")};
        const CreateStages stages = createArchiveStages(options);
        // Exclusions choose what goes in the tar, and do not drop it.
        QCOMPARE(stages.tarOptions.type, ArchiveType::Tar);
        QCOMPARE(stages.tarOptions.volumeSize, 0);
        QVERIFY(!stages.tarOptions.encrypt);
        QVERIFY(!sevenZipFilterSwitches(stages.tarOptions.filters, false).isEmpty());
        QVERIFY(sevenZipFilterSwitches(stages.archiveOptions.filters, false).isEmpty());
        QVERIFY(stages.archiveOptions.encrypt);
        QCOMPARE(stages.archiveOptions.volumeSize, 1000);
        QCOMPARE(archiveExtension(options), QStringLiteral(".tar.7z"));
        QCOMPARE(innerTarName(QStringLiteral("/h/d - 1.tar.7z"), ArchiveType::SevenZip), QStringLiteral("d - 1.tar"));
    }

    void tarBeforeFolders()
    {
        const QStringList others{QStringLiteral("/none/in/cache"), QStringLiteral("/other")};
        QCOMPARE(tarBeforeFolder(QStringLiteral("/none/a.tar.gz"), {QStringLiteral("/none/in")}, others),
                 QStringLiteral("/none"));
        // Inside an input, the tar would hold its own folder.
        QCOMPARE(tarBeforeFolder(QStringLiteral("/none/in/a.tar.gz"), {QStringLiteral("/none/in")}, others),
                 QStringLiteral("/other"));
        QCOMPARE(tarBeforeFolder(QStringLiteral("/none/inside/a.tar.gz"), {QStringLiteral("/none/in")}, others),
                 QStringLiteral("/none/inside"));
    }

    void extractAndTest()
    {
        // Not quiet: zstd's reasons are warnings.
        QCOMPARE(streamExtractArguments(StreamTool::Zstd, QStringLiteral("/h/-a.zst"),
                                        QStringLiteral("/o/-a")),
                 (QStringList{"-d", "--long=31", "-o", "/o/-a", "--", "/h/-a.zst"}));
        QCOMPARE(streamTestArguments(StreamTool::Zstd, QStringLiteral("/h/a.zst")),
                 (QStringList{"-t", "--long=31", "--", "/h/a.zst"}));
        QCOMPARE(streamExtractArguments(StreamTool::Brotli, QStringLiteral("/h/a.br"),
                                        QStringLiteral("/o/a")),
                 (QStringList{"-d", "-o", "/o/a", "--", "/h/a.br"}));
        QCOMPARE(streamTestArguments(StreamTool::Brotli, QStringLiteral("/h/a.br")),
                 (QStringList{"-t", "--", "/h/a.br"}));
    }

    void freeNames()
    {
        // As 7-Zip's -aou and -aot name them: "_1" before the extension.
        const QSet<QString> taken{"/o/a.txt", "/o/a_1.txt", "/o/b"};
        auto exists = [&taken](const QString &path) { return taken.contains(path); };
        QCOMPARE(freeNumberedPath(QStringLiteral("/o/a.txt"), exists), QStringLiteral("/o/a_2.txt"));
        QCOMPARE(freeNumberedPath(QStringLiteral("/o/b"), exists), QStringLiteral("/o/b_1"));
        QCOMPARE(freeNumberedPath(QStringLiteral("/o/c.tar"), exists), QStringLiteral("/o/c_1.tar"));
        QCOMPARE(freeNumberedPath(QStringLiteral("/o/.hidden"), exists), QStringLiteral("/o/.hidden_1"));
    }

    void createCommands()
    {
        SevenZipAddOptions options;
        options.type = ArchiveType::Zstd;
        options.level = CompressionLevel::Maximum;
        const CreateCommand zstd =
            createArchiveCommand(QStringLiteral("/usr/bin/7z"), QStringLiteral("/h/a.txt.zst"),
                                 {QStringLiteral("/h/a.txt")}, options);
        QCOMPARE(zstd.program.section(QLatin1Char('/'), -1), QStringLiteral("zstd"));
        QCOMPARE(zstd.arguments, (QStringList{"-T0", "-q", "-11", "-o", "/h/a.txt.zst", "--", "/h/a.txt"}));
        options.type = ArchiveType::Brotli;
        QCOMPARE(createArchiveCommand(QStringLiteral("7z"), QStringLiteral("o.br"), {QStringLiteral("i")},
                                      options)
                     .program.section(QLatin1Char('/'), -1),
                 QStringLiteral("brotli"));
        options.type = ArchiveType::Zip;
        const CreateCommand zip = createArchiveCommand(QStringLiteral("/usr/bin/7z"),
                                                       QStringLiteral("/h/a.zip"), {QStringLiteral("/h/a")}, options);
        QCOMPARE(zip.program, QStringLiteral("/usr/bin/7z"));
        QCOMPARE(zip.arguments, sevenZipAddArguments(QStringLiteral("/h/a.zip"), {QStringLiteral("/h/a")}, options));
        options.type = ArchiveType::Zpaq;
        const CreateCommand zpaq = createArchiveCommand(
            QStringLiteral("/usr/bin/7z"), QStringLiteral("/h/a.zpaq"),
            {QStringLiteral("/h/a"), QStringLiteral("/h/b")}, options);
        QCOMPARE(zpaq.program.section(QLatin1Char('/'), -1), QStringLiteral("zpaq"));
        QCOMPARE(zpaq.arguments, zpaqAddArguments(QStringLiteral("/h/a.zpaq"),
                                                  {QStringLiteral("/h/a"), QStringLiteral("/h/b")},
                                                  options.level));
        options.type = ArchiveType::Upx;
        const CreateCommand upx = createArchiveCommand(
            QStringLiteral("/usr/bin/7z"), QStringLiteral("/o/prog - 1"), {QStringLiteral("/h/prog")}, options);
        QCOMPARE(upx.program.section(QLatin1Char('/'), -1), QStringLiteral("upx"));
        QCOMPARE(upx.arguments, upxArguments(QStringLiteral("/h/prog"), QStringLiteral("/o/prog - 1"),
                                             options.level));
        QCOMPARE(streamToolForType(ArchiveType::Zstd), std::optional(StreamTool::Zstd));
        QCOMPARE(streamToolForType(ArchiveType::Xz), std::nullopt);
    }

    void linkTargets()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QFile file(dir.filePath(QStringLiteral("a")));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.close();
        QVERIFY(QFile::link(file.fileName(), dir.filePath(QStringLiteral("l"))));
        QCOMPARE(linkTarget(dir.filePath(QStringLiteral("l"))),
                 QFileInfo(file.fileName()).canonicalFilePath());
        QCOMPARE(linkTarget(dir.filePath(QStringLiteral("none"))), dir.filePath(QStringLiteral("none")));
    }

    void tools()
    {
        QCOMPARE(streamToolFor(QStringLiteral("/h/a.zst")), std::optional(StreamTool::Zstd));
        QCOMPARE(streamToolFor(QStringLiteral("/h/a.tzst")), std::optional(StreamTool::Zstd));
        QCOMPARE(streamToolFor(QStringLiteral("/h/a.BR")), std::optional(StreamTool::Brotli));
        QCOMPARE(streamToolFor(QStringLiteral("/h/a.zstd")), std::optional(StreamTool::Zstd));
        QCOMPARE(streamListing(QStringLiteral("/h/a.txt.zstd")).entries.first().path, QStringLiteral("a.txt"));
        QCOMPARE(streamToolFor(QStringLiteral("/h/a.7z")), std::nullopt);
        QCOMPARE(streamToolName(StreamTool::Zstd), QStringLiteral("zstd"));
        QCOMPARE(streamToolName(StreamTool::Brotli), QStringLiteral("brotli"));
    }

    void listing()
    {
        const ArchiveListing listing = streamListing(QStringLiteral("/h/notes.txt.zst"));
        QVERIFY(listing.valid);
        QCOMPARE(listing.entries.size(), 1);
        QCOMPARE(listing.entries.first().path, QStringLiteral("notes.txt"));
        QVERIFY(!listing.entries.first().isFolder);
        QCOMPARE(listing.fileCount, 1);
        QCOMPARE(listing.type, QStringLiteral("zstd"));
        QCOMPARE(streamListing(QStringLiteral("/h/x.tzst")).entries.first().path, QStringLiteral("x.tar"));
        QCOMPARE(streamListing(QStringLiteral("/h/page.html.br")).type, QStringLiteral("brotli"));
    }
};

QTEST_GUILESS_MAIN(TestStreamCommand)
#include "tst_streamcommand.moc"
