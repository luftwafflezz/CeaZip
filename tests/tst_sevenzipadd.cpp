// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for creating archives with 7-Zip (core/backends/SevenZipAddCommand)
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "core/CommandScript.h"
#include "core/backends/SevenZipAddCommand.h"

#include <QFile>
#include <QProcess>
#include <QSet>
#include <QTemporaryDir>
#include <QTest>

using namespace ceazip::core;

Q_DECLARE_METATYPE(ceazip::core::ArchiveType)
Q_DECLARE_METATYPE(ceazip::core::CompressionLevel)

namespace {

QStringList argsFor(const SevenZipAddOptions &options)
{
    return sevenZipAddArguments(QStringLiteral("/out/a.7z"), {QStringLiteral("/in/x")}, options);
}

// The switches only: between "a" and "--".
QStringList switches(const QStringList &args)
{
    const qsizetype end = args.indexOf(QStringLiteral("--"));
    return args.mid(1, end - 1);
}

} // namespace

class TestSevenZipAdd : public QObject
{
    Q_OBJECT

private slots:
    // A list file for many inputs: -scsUTF-8 and @list, before "--"
    // (after it, "@list" is a name).
    void listFile()
    {
        const QStringList args = sevenZipAddArguments(QStringLiteral("/o/x.7z"),
                                                      {QStringLiteral("/d/a"), QStringLiteral("/d/b")}, {});
        const QStringList listed = sevenZipWithListFile(args, QStringLiteral("/t/list"));
        QVERIFY(!listed.contains(QStringLiteral("/d/a")));
        QVERIFY(!listed.contains(QStringLiteral("--")));
        QCOMPARE(listed.last(), QStringLiteral("@/t/list"));
        QCOMPARE(listed.at(listed.size() - 2), QStringLiteral("/o/x.7z"));
        QVERIFY(listed.contains(QStringLiteral("-scsUTF-8")));
        QVERIFY(listed.contains(QStringLiteral("-spd")));
        // 7-Zip trims each line: such names cannot go in a list.
        QVERIFY(sevenZipListKeeps(QStringLiteral("/d/a b")));
        QVERIFY(sevenZipListKeeps(QStringLiteral("/d/\"a\"")));
        QVERIFY(!sevenZipListKeeps(QStringLiteral("/d/a ")));
        QVERIFY(!sevenZipListKeeps(QStringLiteral("/d/a\t")));
        QVERIFY(!sevenZipListKeeps(QStringLiteral(" a")));
        QVERIFY(!sevenZipListKeeps(QStringLiteral("\"a\"")));
    }

    void defaults()
    {
        const QStringList args = argsFor(SevenZipAddOptions{});
        QCOMPARE(args, (QStringList{"a", "-t7z", "-m0=LZMA2", "-mx5", "-bb1", "-bse1", "-bsp2",
                                    "-snl", "-spd", "--", "/out/a.7z", "/in/x"}));
    }

    void types_data()
    {
        QTest::addColumn<ArchiveType>("type");
        QTest::addColumn<QString>("typeSwitch");
        QTest::addColumn<QString>("method");
        QTest::addColumn<bool>("level");
        QTest::newRow("7z") << ArchiveType::SevenZip << "-t7z" << "-m0=LZMA2" << true;
        QTest::newRow("zip") << ArchiveType::Zip << "-tzip" << "-mm=Deflate" << true;
        QTest::newRow("tar") << ArchiveType::Tar << "-ttar" << "" << false;
        QTest::newRow("gzip") << ArchiveType::Gzip << "-tgzip" << "" << true;
        QTest::newRow("bzip2") << ArchiveType::Bzip2 << "-tbzip2" << "" << true;
        QTest::newRow("xz") << ArchiveType::Xz << "-txz" << "" << true;
        QTest::newRow("wim") << ArchiveType::Wim << "-twim" << "" << false;
    }

    void types()
    {
        QFETCH(ArchiveType, type);
        QFETCH(QString, typeSwitch);
        QFETCH(QString, method);
        QFETCH(bool, level);
        SevenZipAddOptions options;
        options.type = type;
        const QStringList s = switches(argsFor(options));
        QCOMPARE(s.first(), typeSwitch);
        QCOMPARE(s.contains(method), !method.isEmpty());
        for (const QString &item : s) {
            QVERIFY2(!method.isEmpty() || (!item.startsWith(QStringLiteral("-m0="))
                                           && !item.startsWith(QStringLiteral("-mm="))),
                     qPrintable(item));
        }
        // Links are stored as links, as PeaZip does (snl7z); not in gzip,
        // bzip2 or xz, which can hold none: they took the link's text for
        // the file's (review finding).
        const bool stream = type == ArchiveType::Gzip || type == ArchiveType::Bzip2 || type == ArchiveType::Xz;
        QCOMPARE(s.contains(QStringLiteral("-snl")), !stream);
        QCOMPARE(s.contains(QStringLiteral("-mx5")), level);
        for (const QString &item : s)
            QVERIFY2(level || !item.startsWith(QStringLiteral("-mx")), qPrintable(item));
    }

    void levels_data()
    {
        QTest::addColumn<CompressionLevel>("level");
        QTest::addColumn<QString>("expected");
        QTest::newRow("store") << CompressionLevel::Store << "-mx0";
        QTest::newRow("fastest") << CompressionLevel::Fastest << "-mx1";
        QTest::newRow("fast") << CompressionLevel::Fast << "-mx3";
        QTest::newRow("normal") << CompressionLevel::Normal << "-mx5";
        QTest::newRow("maximum") << CompressionLevel::Maximum << "-mx7";
        QTest::newRow("ultra") << CompressionLevel::Ultra << "-mx9";
    }

    void levels()
    {
        QFETCH(CompressionLevel, level);
        QFETCH(QString, expected);
        SevenZipAddOptions options;
        options.level = level;
        QVERIFY(switches(argsFor(options)).contains(expected));
    }

    void storeCopies()
    {
        SevenZipAddOptions options;
        options.level = CompressionLevel::Store;
        QVERIFY(switches(argsFor(options)).contains(QStringLiteral("-m0=Copy")));
        options.type = ArchiveType::Zip;
        QVERIFY(switches(argsFor(options)).contains(QStringLiteral("-mm=Copy")));
    }

    void methods()
    {
        QCOMPARE(sevenZipMethods(ArchiveType::SevenZip),
                 (QStringList{"LZMA2", "LZMA", "PPMd", "BZip2", "Deflate"}));
        QCOMPARE(sevenZipMethods(ArchiveType::Zip),
                 (QStringList{"Deflate", "Deflate64", "BZip2", "LZMA", "PPMd"}));
        QVERIFY(sevenZipMethods(ArchiveType::Tar).isEmpty());
        SevenZipAddOptions options;
        options.method = QStringLiteral("PPMd");
        QVERIFY(switches(argsFor(options)).contains(QStringLiteral("-m0=PPMd")));
        options.type = ArchiveType::Zip;
        options.method = QStringLiteral("BZip2");
        QVERIFY(switches(argsFor(options)).contains(QStringLiteral("-mm=BZip2")));
        // A method the type does not have: its default.
        options.method = QStringLiteral("LZMA2");
        QVERIFY(switches(argsFor(options)).contains(QStringLiteral("-mm=Deflate")));
    }

    void solidOff()
    {
        SevenZipAddOptions options;
        options.solid = false;
        QVERIFY(switches(argsFor(options)).contains(QStringLiteral("-ms=off")));
        options.type = ArchiveType::Zip;
        QVERIFY(!switches(argsFor(options)).contains(QStringLiteral("-ms=off")));
    }

    void password()
    {
        SevenZipAddOptions options;
        options.encrypt = true;
        QStringList s = switches(argsFor(options));
        QVERIFY(s.contains(QStringLiteral("-p")));
        QVERIFY(!s.contains(QStringLiteral("-mhe=on")));
        options.encryptNames = true;
        QVERIFY(switches(argsFor(options)).contains(QStringLiteral("-mhe=on")));

        options.type = ArchiveType::Zip;
        s = switches(argsFor(options));
        QVERIFY(s.contains(QStringLiteral("-p")));
        QVERIFY(!s.contains(QStringLiteral("-mhe=on"))); // zip cannot.
        QVERIFY(!s.contains(QStringLiteral("-mem=AES256"))); // ZipCrypto unless asked.
        options.zipAes = true;
        QVERIFY(switches(argsFor(options)).contains(QStringLiteral("-mem=AES256")));

        // No password: no encryption switches at all.
        options = SevenZipAddOptions{};
        options.encryptNames = true;
        s = switches(argsFor(options));
        QVERIFY(!s.contains(QStringLiteral("-p")));
        QVERIFY(!s.contains(QStringLiteral("-mhe=on")));
    }

    void encryptionNeedsAType()
    {
        QVERIFY(canEncrypt(ArchiveType::SevenZip));
        QVERIFY(canEncrypt(ArchiveType::Zip));
        QVERIFY(!canEncrypt(ArchiveType::Tar));
        QVERIFY(!canEncrypt(ArchiveType::Gzip));
        SevenZipAddOptions options;
        options.type = ArchiveType::Tar;
        options.encrypt = true;
        QVERIFY(!switches(argsFor(options)).contains(QStringLiteral("-p")));
    }

    void passwordInputForAdding()
    {
        // 7-Zip 21 and later read the password once; p7zip asks it again to
        // verify. The second line is never read by the first.
        QCOMPARE(sevenZipAddPasswordInput(QStringLiteral("pw")), QByteArray("pw\npw\n"));
    }

    void namesWithTheirExtension()
    {
        QCOMPARE(withoutArchiveExtension(QStringLiteral("backup.zip"), ArchiveType::Zip),
                 QStringLiteral("backup"));
        QCOMPARE(withoutArchiveExtension(QStringLiteral("backup.ZIP"), ArchiveType::Zip),
                 QStringLiteral("backup"));
        QCOMPARE(withoutArchiveExtension(QStringLiteral("backup.zip"), ArchiveType::SevenZip),
                 QStringLiteral("backup.zip"));
        QCOMPARE(withoutArchiveExtension(QStringLiteral(".7z"), ArchiveType::SevenZip),
                 QStringLiteral(".7z"));
    }

    void shellQuoting_data()
    {
        QTest::addColumn<QString>("argument");
        QTest::addColumn<QString>("quoted");
        QTest::newRow("plain") << "-mx5" << "-mx5";
        QTest::newRow("path") << "/home/u/a.7z" << "/home/u/a.7z";
        QTest::newRow("space") << "/home/u/my notes" << "'/home/u/my notes'";
        QTest::newRow("quote") << "it's" << "'it'\\''s'";
        QTest::newRow("dollar") << "$HOME" << "'$HOME'";
        QTest::newRow("star") << "a*.txt" << "'a*.txt'";
        QTest::newRow("bang") << "-i!x" << "'-i!x'";
        QTest::newRow("empty") << "" << "''";
    }

    void shellQuoting()
    {
        QFETCH(QString, argument);
        QFETCH(QString, quoted);
        QCOMPARE(shellQuoted(argument), quoted);
    }

    void scripts()
    {
        const QString script = commandScript(QStringLiteral("/usr/bin/7z"),
                                             {QStringLiteral("a"), QStringLiteral("-p"),
                                              QStringLiteral("--"), QStringLiteral("/h/my a.7z")},
                                             {});
        QVERIFY(script.startsWith(QStringLiteral("#!/bin/sh\n")));
        QVERIFY(script.contains(QStringLiteral("\n/usr/bin/7z a -p -- '/h/my a.7z'\n")));
        QVERIFY(script.endsWith(QLatin1Char('\n')));
        QCOMPARE(commandLine(QStringLiteral("7z"), {QStringLiteral("a"), QStringLiteral("x y")}),
                 QStringLiteral("7z a 'x y'"));
    }

    void scriptRefusesExistingArchive()
    {
        // Run again, the script must not add to the archive its first run
        // made: it stops instead.
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString archive = dir.filePath(QStringLiteral("it's a.7z"));
        const QString marker = dir.filePath(QStringLiteral("ran"));
        const QString script = commandScript(QStringLiteral("touch"), {marker}, {archive, archive + ".001"});
        auto run = [&script]() {
            QProcess sh;
            sh.start(QStringLiteral("/bin/sh"), {QStringLiteral("-c"), script});
            sh.waitForFinished();
            return sh.exitCode();
        };
        QCOMPARE(run(), 0);
        QVERIFY(QFile::exists(marker));
        QVERIFY(QFile::remove(marker));
        QFile volume(archive + ".001");
        QVERIFY(volume.open(QIODevice::WriteOnly));
        volume.close();
        QVERIFY(run() != 0);
        QVERIFY(!QFile::exists(marker));
    }

    void volumes()
    {
        SevenZipAddOptions options;
        options.volumeSize = 700LL * 1024 * 1024;
        QVERIFY(switches(argsFor(options)).contains(QStringLiteral("-v734003200")));
    }

    // Adding, filters exclude (include only applies when extracting).
    void excludeFilters()
    {
        SevenZipAddOptions options;
        options.filters.enabled = true;
        options.filters.exclude = {QStringLiteral("*.log"), QStringLiteral("tmp")};
        options.filters.includeOnly = {QStringLiteral("*.txt")};
        QStringList args = sevenZipAddArguments(QStringLiteral("/out/a.7z"), {QStringLiteral("/in/d")}, options);
        const qsizetype end = args.indexOf(QStringLiteral("--"));
        QVERIFY(args.indexOf(QStringLiteral("-xr!*.log")) >= 0 && args.indexOf(QStringLiteral("-xr!*.log")) < end);
        QVERIFY(args.contains(QStringLiteral("-xr!tmp")));
        QVERIFY(args.filter(QStringLiteral("-i")).filter(QStringLiteral("*.txt")).isEmpty());
        QVERIFY(!args.contains(QStringLiteral("-spd")));
        options.filters.enabled = false;
        args = sevenZipAddArguments(QStringLiteral("/out/a.7z"), {QStringLiteral("/in/d")}, options);
        QVERIFY(!args.contains(QStringLiteral("-xr!*.log")));
        QVERIFY(args.contains(QStringLiteral("-spd")));
    }

    void inputsAfterArchive()
    {
        const QStringList args = sevenZipAddArguments(
            QStringLiteral("/out/-a.7z"), {QStringLiteral("/in/-x"), QStringLiteral("/in/y z")},
            SevenZipAddOptions{});
        const qsizetype end = args.indexOf(QStringLiteral("--"));
        QCOMPARE(args.mid(end + 1), (QStringList{"/out/-a.7z", "/in/-x", "/in/y z"}));
    }

    void extensions_data()
    {
        QTest::addColumn<ArchiveType>("type");
        QTest::addColumn<QString>("extension");
        QTest::newRow("7z") << ArchiveType::SevenZip << ".7z";
        QTest::newRow("zip") << ArchiveType::Zip << ".zip";
        QTest::newRow("tar") << ArchiveType::Tar << ".tar";
        QTest::newRow("gzip") << ArchiveType::Gzip << ".gz";
        QTest::newRow("bzip2") << ArchiveType::Bzip2 << ".bz2";
        QTest::newRow("xz") << ArchiveType::Xz << ".xz";
        QTest::newRow("wim") << ArchiveType::Wim << ".wim";
        QTest::newRow("zstd") << ArchiveType::Zstd << ".zst";
        QTest::newRow("brotli") << ArchiveType::Brotli << ".br";
        QTest::newRow("zpaq") << ArchiveType::Zpaq << ".zpaq";
        // Executables keep their name.
        QTest::newRow("upx") << ArchiveType::Upx << "";
    }

    void extensions()
    {
        QFETCH(ArchiveType, type);
        QFETCH(QString, extension);
        QCOMPARE(archiveExtension(type), extension);
    }

    void singleFileTypes()
    {
        QVERIFY(takesSingleFile(ArchiveType::Gzip));
        QVERIFY(takesSingleFile(ArchiveType::Bzip2));
        QVERIFY(takesSingleFile(ArchiveType::Xz));
        QVERIFY(takesSingleFile(ArchiveType::Zstd));
        QVERIFY(takesSingleFile(ArchiveType::Brotli));
        QVERIFY(!canEncrypt(ArchiveType::Zstd));
        QVERIFY(sevenZipMethods(ArchiveType::Brotli).isEmpty());
        QVERIFY(!takesSingleFile(ArchiveType::SevenZip));
        QVERIFY(!takesSingleFile(ArchiveType::Tar));
        QVERIFY(!takesSingleFile(ArchiveType::Zpaq));
        QVERIFY(!canEncrypt(ArchiveType::Zpaq));
        QVERIFY(takesSingleFile(ArchiveType::Upx));
        QVERIFY(!canEncrypt(ArchiveType::Upx));
        QVERIFY(!sevenZipWrites(ArchiveType::Upx));
        QVERIFY(sevenZipMethods(ArchiveType::Zpaq).isEmpty());
    }

    void baseNames_data()
    {
        QTest::addColumn<QStringList>("inputs");
        QTest::addColumn<bool>("singleFileType");
        QTest::addColumn<QString>("name");
        QTest::newRow("file") << QStringList{"/h/notes.txt"} << false << "notes";
        QTest::newRow("two dots") << QStringList{"/h/a.tar.gz"} << false << "a.tar";
        QTest::newRow("no extension") << QStringList{"/h/Makefile"} << false << "Makefile";
        QTest::newRow("folder") << QStringList{"/h/photos.2026/"} << false << "photos.2026";
        QTest::newRow("several") << QStringList{"/h/w/a.txt", "/h/w/b"} << false << "w";
        QTest::newRow("several at root") << QStringList{"/a", "/b"} << false << "archive";
        QTest::newRow("gzip keeps name") << QStringList{"/h/notes.txt"} << true << "notes.txt";
        QTest::newRow("dot file") << QStringList{"/h/.bashrc"} << false << ".bashrc";
    }

    void baseNames()
    {
        QFETCH(QStringList, inputs);
        QFETCH(bool, singleFileType);
        QFETCH(QString, name);
        // Folders are told apart by the probe; a trailing '/' marks them here.
        auto isFolder = [](const QString &path) { return path.endsWith(QLatin1Char('/')); };
        QCOMPARE(baseArchiveName(inputs, singleFileType, isFolder), name);
    }

    void uniqueNames_data()
    {
        QTest::addColumn<QString>("path");
        QTest::addColumn<QStringList>("existing");
        QTest::addColumn<bool>("split");
        QTest::addColumn<QString>("expected");
        QTest::newRow("free") << "/o/a.7z" << QStringList{} << false << "/o/a.7z";
        QTest::newRow("taken") << "/o/a.7z" << QStringList{"/o/a.7z"} << false << "/o/a - 1.7z";
        QTest::newRow("taken twice") << "/o/a.7z" << QStringList{"/o/a.7z", "/o/a - 1.7z"} << false
                                     << "/o/a - 2.7z";
        QTest::newRow("tar stays") << "/o/a.tar.gz" << QStringList{"/o/a.tar.gz"} << false
                                   << "/o/a - 1.tar.gz";
        QTest::newRow("volume taken") << "/o/a.7z" << QStringList{"/o/a.7z.001"} << true
                                      << "/o/a - 1.7z";
        QTest::newRow("volume free") << "/o/a.7z" << QStringList{"/o/a.7z.001"} << false
                                     << "/o/a.7z";
        // PEA volumes: name.000001.pea.
        QTest::newRow("pea volume taken") << "/o/a.pea" << QStringList{"/o/a.000001.pea"} << true
                                          << "/o/a - 1.pea";
        QTest::newRow("pea taken by volumes") << "/o/a.pea" << QStringList{"/o/a.000001.pea"} << false
                                              << "/o/a.pea";
    }

    void uniqueNames()
    {
        QFETCH(QString, path);
        QFETCH(QStringList, existing);
        QFETCH(bool, split);
        QFETCH(QString, expected);
        const QSet<QString> taken(existing.cbegin(), existing.cend());
        auto exists = [&taken](const QString &candidate) { return taken.contains(candidate); };
        QCOMPARE(uniqueArchivePath(path, split, exists), expected);
    }

    void volumePresetSizes()
    {
        const QList<VolumePreset> presets = volumePresets();
        QVERIFY(presets.size() >= 10);
        auto size = [&presets](const char *name) {
            for (const VolumePreset &preset : presets) {
                if (preset.name == QLatin1String(name))
                    return preset.bytes;
            }
            return qint64(-1);
        };
        // PeaZip's sizes.
        QCOMPARE(size("CD 700 MB"), 700LL * 1024 * 1024);
        QCOMPARE(size("FAT32 4092 MB"), 4092LL * 1024 * 1024);
        QCOMPARE(size("DVD 4.7 GB"), 4480LL * 1024 * 1024);
        QCOMPARE(size("Blu-ray 25 GB"), 23040LL * 1024 * 1024);
    }
};

QTEST_GUILESS_MAIN(TestSevenZipAdd)
#include "tst_sevenzipadd.moc"
