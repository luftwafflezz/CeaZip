// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for ACE listings and unace commands (core/backends/AceCommand)
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "core/backends/AceCommand.h"

#include "AceWriter.h"

#include <QFile>
#include <QTemporaryDir>
#include <QTest>

using namespace ceazip::core;
using testsupport::AceItem;
using testsupport::AceWriter;

class TestAceCommand : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;

    QString write(const QByteArray &bytes)
    {
        const QString path = m_dir.filePath(QStringLiteral("t.ace"));
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size())
            qFatal("cannot write %s", qPrintable(path));
        return path;
    }

private slots:
    void initTestCase() { QVERIFY(m_dir.isValid()); }

    void commands()
    {
        // -y: never wait on a question (stdin is closed).
        QCOMPARE(aceTestArguments(QStringLiteral("/h/a b.ace")),
                 (QStringList{"t", "-y", "/h/a b.ace"}));
        // The folder ends with "/", as unace wants its base folder.
        QCOMPARE(aceExtractArguments(QStringLiteral("/h/a.ace"), QStringLiteral("/o/x")),
                 (QStringList{"x", "-y", "/h/a.ace", "/o/x/"}));
    }

    void listsEntries()
    {
        const QString path = write(AceWriter::archive({
            {"docs", {}, true},
            {"docs\\a.txt", "a\n"},
            {"docs\\sub\\b c.txt", "spaces\n"},
            {"notes.txt", "notes\n"},
        }));
        const ArchiveListing listing = readAceListing(path);
        QCOMPARE(listing.errors, QStringList{});
        QVERIFY(listing.valid);
        QCOMPARE(listing.type, QStringLiteral("ace"));
        QCOMPARE(listing.entries.size(), 4);

        const ArchiveEntry &folder = listing.entries.at(0);
        QCOMPARE(folder.path, QStringLiteral("docs"));
        QVERIFY(folder.isFolder);
        QVERIFY(folder.extension.isEmpty());

        const ArchiveEntry &file = listing.entries.at(2);
        QCOMPARE(file.path, QStringLiteral("docs/sub/b c.txt"));
        QCOMPARE(file.name, QStringLiteral("b c.txt"));
        QCOMPARE(file.extension, QStringLiteral(".txt"));
        QCOMPARE(file.size, std::optional<quint64>(7));
        QCOMPARE(file.packedSize, std::optional<quint64>(7));
        QCOMPARE(file.modified, QStringLiteral("2026-12-10 12:30:00"));
        QCOMPARE(file.method, QStringLiteral("stored"));
        QVERIFY(!file.encrypted);

        QCOMPARE(listing.fileCount, 3);
        QCOMPARE(listing.folderCount, 1);
        QCOMPARE(listing.totalSize, 15ULL);
        QVERIFY(!listing.encrypted);
    }

    void longNames()
    {
        // unace's own list stops with a buffer overflow past ~75 characters.
        const QByteArray name = "dir\\" + QByteArray(200, 'N') + ".txt";
        const ArchiveListing listing = readAceListing(write(AceWriter::archive({{name, "z\n"}})));
        QVERIFY(listing.valid);
        QCOMPARE(listing.entries.first().path.size(), 208);
    }

    void encrypted()
    {
        AceItem item{"secret.txt", "s\n"};
        item.flags |= 0x4000;
        const ArchiveListing listing = readAceListing(write(AceWriter::archive({item})));
        QVERIFY(listing.valid);
        QVERIFY(listing.entries.first().encrypted);
        QVERIFY(listing.encrypted);
    }

    void skipsOtherBlocks()
    {
        // A recovery record (type 2) with 5 bytes of data after it.
        QByteArray recovery;
        recovery.append(char(2));
        recovery.append("\x01\x00", 2); // ADDSIZE.
        recovery.append("\x05\x00\x00\x00", 4);
        const QByteArray bytes = AceWriter::mainHeader() + AceWriter::block(recovery)
            + QByteArray(5, 'r') + AceWriter::fileHeader({"after.txt", "x\n"});
        const ArchiveListing listing = readAceListing(write(bytes));
        QVERIFY(listing.valid);
        QCOMPARE(listing.entries.size(), 1);
        QCOMPARE(listing.entries.first().path, QStringLiteral("after.txt"));
    }

    void headersInsideData()
    {
        // unace skips a file's data only when ADDSIZE says it follows:
        // without it, "data" holding a header is read as one, unlisted.
        const QByteArray hidden = AceWriter::fileHeader({"..\\..\\EVIL", "evil\n"});
        AceItem cover{"cover.txt", hidden};
        cover.flags = 0;
        const ArchiveListing listing = readAceListing(write(AceWriter::mainHeader()
                                                            + AceWriter::fileHeader(cover)));
        QVERIFY(!listing.valid);
        // Nothing follows an empty file either way.
        AceItem empty{"empty.txt", {}};
        empty.flags = 0;
        QVERIFY(readAceListing(write(AceWriter::archive({empty, {"next.txt", "n"}}))).valid);
    }

    void sizesAsUnaceReadsThem()
    {
        // unace takes 64-bit sizes from flag 0x0004; a header whose type
        // says otherwise is read differently by the two.
        AceItem wide{"a.txt", "a"};
        wide.flags |= 0x0004;
        QVERIFY(!readAceListing(write(AceWriter::archive({wide}))).valid);
        QByteArray block = AceWriter::fileHeader({"b.txt", "b"});
        block[4] = char(3); // Type: 64-bit file, without the flag.
        const quint16 crc = quint16(AceWriter::crc(block.mid(4, block.size() - 5)) & 0xFFFFu);
        block[0] = char(crc & 0xFF);
        block[1] = char(crc >> 8);
        QVERIFY(!readAceListing(write(AceWriter::mainHeader() + block)).valid);
    }

    void volumes()
    {
        // unace goes on to .c00 by itself, unchecked: refused.
        QVERIFY(!readAceListing(write(AceWriter::archive({{"a.txt", "a"}}, 0x0800))).valid);
        AceItem continued{"a.txt", "a"};
        continued.flags |= 0x2000;
        QVERIFY(!readAceListing(write(AceWriter::archive({continued}))).valid);
        AceItem before{"b.txt", "b"};
        before.flags |= 0x1000;
        QVERIFY(!readAceListing(write(AceWriter::archive({before}))).valid);
    }

    void notAce_data()
    {
        QTest::addColumn<QByteArray>("bytes");
        QTest::newRow("text") << QByteArray("not an archive at all, really not\n");
        QTest::newRow("empty") << QByteArray();
        QByteArray header = AceWriter::mainHeader();
        header[0] = char(header[0] ^ 1);
        QTest::newRow("bad header CRC") << header;
        const QByteArray whole = AceWriter::archive({{"a.txt", "0123456789"}});
        QTest::newRow("cut in a header") << whole.left(whole.size() - 15);
        QTest::newRow("cut in the data") << whole.left(whole.size() - 3);
    }

    void notAce()
    {
        QFETCH(QByteArray, bytes);
        const ArchiveListing listing = readAceListing(write(bytes));
        QVERIFY(!listing.valid);
        QVERIFY(!listing.errors.isEmpty());
    }

    void missingFile()
    {
        const ArchiveListing listing = readAceListing(m_dir.filePath(QStringLiteral("gone.ace")));
        QVERIFY(!listing.valid);
        QVERIFY(!listing.errors.isEmpty());
    }

    void unsafePaths()
    {
        const ArchiveListing listing = readAceListing(write(AceWriter::archive({
            {"ok\\a.txt", "a"},
            {"..\\..\\up.txt", "u"},
            {"a/../../b", "b"},
            {"\\abs\\root.txt", "r"},
            {"/abs/slash.txt", "s"},
            {"..x\\fine", "f"},
            {"C:DRV1.txt", "1"},
            {"x:y\\f", "2"},
            {"notes:2026.txt", "3"},
        })));
        QVERIFY(listing.valid);
        // unace writes "../" where it leads, absolute names at that path,
        // and "C:" names beside the archive.
        QCOMPARE(unsafeAcePaths(listing.entries),
                 (QStringList{"../../up.txt", "a/../../b", "/abs/root.txt", "/abs/slash.txt",
                              "C:DRV1.txt", "x:y/f"}));
    }
};

QTEST_GUILESS_MAIN(TestAceCommand)
#include "tst_acecommand.moc"
