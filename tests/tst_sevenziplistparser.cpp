// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for core/backends/SevenZipListParser
// Copyright (C) 2026 _luftwaffle and CeaZip contributors
//
// The files in data/7z are output of 7-Zip 26.06 for small test archives.

#include "core/backends/SevenZipListParser.h"

#include <QFile>
#include <QTest>

using namespace ceazip::core;

namespace {

QString readData(const char *name)
{
    QFile file(QStringLiteral(CEAZIP_TEST_DATA_DIR "/7z/") + QLatin1StringView(name));
    if (!file.open(QIODevice::ReadOnly))
        qFatal("cannot open test data %s", name);
    return QString::fromUtf8(file.readAll());
}

const ArchiveEntry *findEntry(const ArchiveListing &listing, const QString &path)
{
    for (const ArchiveEntry &e : listing.entries) {
        if (e.path == path)
            return &e;
    }
    return nullptr;
}

} // namespace

class TestSevenZipListParser : public QObject
{
    Q_OBJECT

private slots:
    void sevenZipArchive()
    {
        const ArchiveListing listing = parseSevenZipTechnicalListing(readData("list-7z.txt"));
        QVERIFY(listing.valid);
        QCOMPARE(listing.type, QStringLiteral("7z"));
        QCOMPARE(listing.method, QStringLiteral("LZMA2:12"));
        QVERIFY(!listing.encrypted);
        QVERIFY(listing.errors.isEmpty());
        QCOMPARE(listing.entries.size(), 3);
        QCOMPARE(listing.folderCount, 1);
        QCOMPARE(listing.fileCount, 2);
        QCOMPARE(listing.totalSize, quint64(5));

        const ArchiveEntry *dir = findEntry(listing, QStringLiteral("dir"));
        QVERIFY(dir);
        QVERIFY(dir->isFolder);
        QVERIFY(dir->extension.isEmpty());
        QVERIFY(dir->checksum.isEmpty());

        const ArchiveEntry *file = findEntry(listing, QStringLiteral("dir/a.txt"));
        QVERIFY(file);
        QVERIFY(!file->isFolder);
        QCOMPARE(file->name, QStringLiteral("a.txt"));
        QCOMPARE(file->extension, QStringLiteral(".txt"));
        QCOMPARE(file->size, std::optional<quint64>(3));
        // Solid block: packed size is reported only for the first file.
        QCOMPARE(file->packedSize, std::nullopt);
        QCOMPARE(file->modified, QStringLiteral("2026-12-09 12:21:10.1792624"));
        QCOMPARE(file->attributes, QStringLiteral("A -rw-r--r--"));
        QCOMPARE(file->checksum, QStringLiteral("ED6F7A7A"));
        QCOMPARE(file->method, QStringLiteral("LZMA2:12"));

        // A name with characters that mean something to a shell or to 7z.
        const ArchiveEntry *odd = findEntry(listing, QStringLiteral("-dash%.txt"));
        QVERIFY(odd);
        QCOMPARE(odd->packedSize, std::optional<quint64>(9));
    }

    void encryptedHeaders()
    {
        const ArchiveListing listing =
            parseSevenZipTechnicalListing(readData("list-7z-encrypted-headers.txt"));
        QVERIFY(listing.valid);
        QVERIFY(listing.encrypted);
        QCOMPARE(listing.method, QStringLiteral("LZMA2:12 7zAES"));
        QCOMPARE(listing.entries.size(), 3);
    }

    void encryptedZipEntries()
    {
        const ArchiveListing listing =
            parseSevenZipTechnicalListing(readData("list-zip-encrypted.txt"));
        QVERIFY(listing.valid);
        QCOMPARE(listing.type, QStringLiteral("zip"));
        QVERIFY(listing.encrypted);
        const ArchiveEntry *file = findEntry(listing, QStringLiteral("dir/a.txt"));
        QVERIFY(file);
        QVERIFY(file->encrypted);
        QCOMPARE(file->method, QStringLiteral("AES-256 Store"));
        const ArchiveEntry *dir = findEntry(listing, QStringLiteral("dir"));
        QVERIFY(dir);
        QVERIFY(dir->isFolder);
        QVERIFY(!dir->encrypted);
    }

    void encryptedFlagWithoutAesMethod()
    {
        // ZipCrypto: only the "Encrypted = +" line says the item is encrypted.
        const QString text = QStringLiteral("--\nType = zip\n\n----------\n"
                                            "Path = a.txt\nEncrypted = +\nMethod = ZipCrypto Deflate\n\n"
                                            "Path = b.txt\nEncrypted = -\nMethod = Deflate\n\n");
        const ArchiveListing listing = parseSevenZipTechnicalListing(text);
        QVERIFY(listing.encrypted);
        QVERIFY(findEntry(listing, QStringLiteral("a.txt"))->encrypted);
        QVERIFY(!findEntry(listing, QStringLiteral("b.txt"))->encrypted);
    }

    void wrongPasswordIsNotValid()
    {
        const ArchiveListing out =
            parseSevenZipTechnicalListing(readData("list-wrong-password.stdout.txt"));
        QVERIFY(!out.valid);
        QVERIFY(out.entries.isEmpty());
        // 7z writes the error itself to stderr.
        const ArchiveListing err =
            parseSevenZipTechnicalListing(readData("list-wrong-password.stderr.txt"));
        QCOMPARE(err.errors,
                 QStringList{QStringLiteral("enc.7z : Cannot open encrypted archive. Wrong password?")});
    }

    void notAnArchive()
    {
        QVERIFY(!parseSevenZipTechnicalListing(readData("list-not-archive.stdout.txt")).valid);
        const ArchiveListing err =
            parseSevenZipTechnicalListing(readData("list-not-archive.stderr.txt"));
        QCOMPARE(err.errors,
                 QStringList{QStringLiteral("src/dir/a.txt : Cannot open the file as archive")});
    }

    void singleStreamNamedAfterArchive()
    {
        // bzip2 and xz keep no name: the item is the archive's name
        // without its extension, as PeaZip shows it.
        const ArchiveListing listing = parseSevenZipTechnicalListing(readData("list-bzip2.txt"));
        QVERIFY(listing.valid);
        QCOMPARE(listing.entries.size(), 1);
        QCOMPARE(listing.entries.first().path, QStringLiteral("notes.txt"));
        QCOMPARE(listing.entries.first().name, QStringLiteral("notes.txt"));
        QVERIFY(!listing.entries.first().isFolder);
        QCOMPARE(listing.fileCount, 1);
    }

    void streamItemNames_data()
    {
        QTest::addColumn<QString>("archive");
        QTest::addColumn<QString>("item");
        QTest::newRow("bz2") << "notes.txt.bz2" << "notes.txt";
        QTest::newRow("xz") << "data.xz" << "data";
        QTest::newRow("txz") << "t.txz" << "t.tar";
        QTest::newRow("tbz2") << "t.tbz2" << "t.tar";
        QTest::newRow("tbz") << "t.tbz" << "t.tar";
        QTest::newRow("tgz") << "t.tgz" << "t.tar";
        QTest::newRow("volume") << "v.xz.001" << "v";
        QTest::newRow("no extension") << "stream" << "stream";
    }

    void streamItemNames()
    {
        QFETCH(QString, archive);
        QFETCH(QString, item);
        QCOMPARE(sevenZipStreamItemName(archive), item);
    }

    void windowsLineEndings()
    {
        QString text = readData("list-7z.txt");
        text.replace(QLatin1Char('\n'), QStringLiteral("\r\n"));
        const ArchiveListing listing = parseSevenZipTechnicalListing(text);
        QVERIFY(listing.valid);
        QCOMPARE(listing.entries.size(), 3);
        QCOMPARE(findEntry(listing, QStringLiteral("dir/a.txt"))->checksum,
                 QStringLiteral("ED6F7A7A"));
    }

    void duplicateFoldersDropped()
    {
        const QString text = QStringLiteral("--\nType = tar\n\n----------\n"
                                            "Path = Dir\nFolder = +\n\n"
                                            "Path = dir\nFolder = +\n\n"
                                            "Path = dir/x\nSize = 1\n\n");
        const ArchiveListing listing = parseSevenZipTechnicalListing(text);
        QCOMPARE(listing.entries.size(), 2);
        QCOMPARE(listing.folderCount, 1);
        QCOMPARE(listing.fileCount, 1);
    }

    void headerWarningsAndErrors()
    {
        const QString text = QStringLiteral("--\nType = zip\nERRORS:\nHeaders Error\n"
                                            "WARNINGS:\nThere are data after the end of archive\n"
                                            "\n----------\n");
        const ArchiveListing listing = parseSevenZipTechnicalListing(text);
        QVERIFY(listing.valid);
        QCOMPARE(listing.errors, QStringList{QStringLiteral("Headers Error")});
        QCOMPARE(listing.warnings,
                 QStringList{QStringLiteral("There are data after the end of archive")});
    }

    void valueContainingEquals()
    {
        const QString text =
            QStringLiteral("--\nType = 7z\n\n----------\nPath = a = b.txt\nSize = 1\n\n");
        const ArchiveListing listing = parseSevenZipTechnicalListing(text);
        QCOMPARE(listing.entries.size(), 1);
        QCOMPARE(listing.entries.first().path, QStringLiteral("a = b.txt"));
    }

    void runWithWrongPasswordNeedsPassword()
    {
        const ArchiveListing listing =
            sevenZipListingFromRun(readData("list-wrong-password.stdout.txt"),
                                   readData("list-wrong-password.stderr.txt"));
        QVERIFY(!listing.valid);
        QVERIFY(listing.needsPassword);
        QCOMPARE(listing.errors,
                 QStringList{QStringLiteral("enc.7z : Cannot open encrypted archive. Wrong password?")});
    }

    void runOnNonArchiveReportsError()
    {
        const ArchiveListing listing =
            sevenZipListingFromRun(readData("list-not-archive.stdout.txt"),
                                   readData("list-not-archive.stderr.txt"));
        QVERIFY(!listing.valid);
        QVERIFY(!listing.needsPassword);
        QCOMPARE(listing.errors,
                 QStringList{QStringLiteral("src/dir/a.txt : Cannot open the file as archive")});
    }

    void runOnNonArchiveWithArchiveExtension()
    {
        // A file named .7z that is not a 7z archive: 7z reports the open
        // error on an "Open ERROR:" line and the reason under "ERRORS:".
        const ArchiveListing listing =
            sevenZipListingFromRun(readData("list-fake-7z.stdout.txt"),
                                   readData("list-fake-7z.stderr.txt"));
        QVERIFY(!listing.valid);
        QVERIFY(!listing.needsPassword);
        QVERIFY2(listing.errors.contains(QStringLiteral("Cannot open the file as [7z] archive")),
                 qPrintable(listing.errors.join(QLatin1Char('|'))));
        QVERIFY(listing.errors.contains(QStringLiteral("Is not archive")));
    }

    void runOnValidArchive()
    {
        const ArchiveListing listing =
            sevenZipListingFromRun(readData("list-7z.txt"), QString());
        QVERIFY(listing.valid);
        QVERIFY(!listing.needsPassword);
        QCOMPARE(listing.entries.size(), 3);
        QVERIFY(listing.errors.isEmpty());
    }

    void runKeepsErrorsFromBothStreams()
    {
        const QString out = QStringLiteral("--\nType = zip\nERRORS:\nHeaders Error\n\n----------\n"
                                           "Path = a\nSize = 1\n\n");
        const QString err = QStringLiteral("ERROR: Data Error : a\n");
        const ArchiveListing listing = sevenZipListingFromRun(out, err);
        QVERIFY(listing.valid);
        QCOMPARE(listing.errors,
                 (QStringList{QStringLiteral("Headers Error"), QStringLiteral("Data Error : a")}));
    }

    void emptyOutput()
    {
        const ArchiveListing listing = parseSevenZipTechnicalListing(QString());
        QVERIFY(!listing.valid);
        QVERIFY(listing.entries.isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestSevenZipListParser)
#include "tst_sevenziplistparser.moc"
