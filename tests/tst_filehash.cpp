// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for file hashing and comparing (PeaZip's CHECK and COMPARE)
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "pea/Checksum.h"
#include "pea/FileTools.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

#include <botan/hash.h>

using namespace ceazip::pea;

namespace {

bool writeFile(const QString &path, const QByteArray &contents)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

// Botan's MD4 (Qt's goes through OpenSSL, which leaks under the
// sanitizers).
QByteArray md4(const QByteArray &data)
{
    auto hash = Botan::HashFunction::create_or_throw("MD4");
    hash->update(reinterpret_cast<const uint8_t *>(data.constData()), size_t(data.size()));
    const std::vector<uint8_t> digest = hash->final_stdvec();
    return QByteArray(reinterpret_cast<const char *>(digest.data()), qsizetype(digest.size()));
}

} // namespace

class TestFileHash : public QObject
{
    Q_OBJECT

    QTemporaryDir m_dir;

    QString file(const QString &name, const QByteArray &contents)
    {
        const QString path = m_dir.filePath(name);
        if (!writeFile(path, contents))
            qFatal("cannot write %s", qPrintable(path));
        return path;
    }

    QString hash(const QString &path, Hash algorithm, HashFormat format = HashFormat::Hex)
    {
        QString error;
        const std::optional<QStringList> values = hashFile(path, {algorithm}, format, {}, &error);
        if (!values)
            return QStringLiteral("error: ") + error;
        return values->value(0);
    }

private slots:
    void names()
    {
        // pea's names, and the ones peach.pas passes.
        QCOMPARE(hashNamed(QStringLiteral("crc32")), Hash::Crc32);
        QCOMPARE(hashNamed(QStringLiteral("ED2K")), Hash::Ed2k);
        QCOMPARE(hashNamed(QStringLiteral("eDonkey")), Hash::Ed2k);
        QCOMPARE(hashNamed(QStringLiteral("Ripemd160")), Hash::Ripemd160);
        QCOMPARE(hashNamed(QStringLiteral("SHA3_256")), Hash::Sha3_256);
        QCOMPARE(hashNamed(QStringLiteral("Whirlpool512")), Hash::Whirlpool);
        QVERIFY(!hashNamed(QStringLiteral("SHA999")));
        QCOMPARE(allHashes().size(), 17);
        QCOMPARE(hashName(Hash::Sha3_512), QStringLiteral("SHA3_512"));
    }

    // The standard check values of "123456789", shown as pea shows them.
    void checkValues_data()
    {
        QTest::addColumn<Hash>("algorithm");
        QTest::addColumn<HashFormat>("format");
        QTest::addColumn<QString>("value");
        QTest::newRow("adler32") << Hash::Adler32 << HashFormat::Hex << "091e01de";
        QTest::newRow("adler32 lsb") << Hash::Adler32 << HashFormat::LsbHex << "de011e09";
        QTest::newRow("crc16") << Hash::Crc16 << HashFormat::Hex << "31c3";
        QTest::newRow("crc16 lsb") << Hash::Crc16 << HashFormat::LsbHex << "c331";
        // pea leaves CRC24 in upper case, and its LSB form is the 32-bit word.
        QTest::newRow("crc24") << Hash::Crc24 << HashFormat::Hex << "21CF02";
        QTest::newRow("crc24 lsb") << Hash::Crc24 << HashFormat::LsbHex << "02CF2100";
        QTest::newRow("crc24 base64") << Hash::Crc24 << HashFormat::Base64 << "Ic8C";
        QTest::newRow("crc32") << Hash::Crc32 << HashFormat::Hex << "cbf43926";
        QTest::newRow("crc32 lsb") << Hash::Crc32 << HashFormat::LsbHex << "2639f4cb";
        QTest::newRow("crc32 base64") << Hash::Crc32 << HashFormat::Base64 << "Jjn0yw==";
        QTest::newRow("md5") << Hash::Md5 << HashFormat::Hex << "25f9e794323b453885f5181f1b624d0b";
        QTest::newRow("md5 lsb, as hex") << Hash::Md5 << HashFormat::LsbHex << "25f9e794323b453885f5181f1b624d0b";
        QTest::newRow("sha256")
            << Hash::Sha256 << HashFormat::Hex << "15e2b0d3c33891ebb0f1ef609ec419420c20e320ce94c65fbc8c3312448eb225";
        QTest::newRow("sha1") << Hash::Sha1 << HashFormat::Hex << "f7c3bc1d808e04732adf679965ccc34ca7ae3441";
        QTest::newRow("md4") << Hash::Md4 << HashFormat::Hex << QString::fromLatin1(md4("123456789").toHex());
        QTest::newRow("ed2k, one chunk") << Hash::Ed2k << HashFormat::Hex
                                         << QString::fromLatin1(md4("123456789").toHex());
    }

    void checkValues()
    {
        QFETCH(Hash, algorithm);
        QFETCH(HashFormat, format);
        QFETCH(QString, value);
        QCOMPARE(hash(file(QStringLiteral("nine"), "123456789"), algorithm, format), value);
    }

    void pathsHashedLikeVolumeTags_data()
    {
        QTest::addColumn<Hash>("algorithm");
        QTest::addColumn<Algorithm>("tag");
        QTest::newRow("crc64") << Hash::Crc64 << Algorithm::Crc64;
        QTest::newRow("ripemd160") << Hash::Ripemd160 << Algorithm::Ripemd160;
        QTest::newRow("blake2s") << Hash::Blake2s << Algorithm::Blake2s;
        QTest::newRow("blake2b") << Hash::Blake2b << Algorithm::Blake2b;
        QTest::newRow("sha512") << Hash::Sha512 << Algorithm::Sha512;
        QTest::newRow("sha3_256") << Hash::Sha3_256 << Algorithm::Sha3_256;
        QTest::newRow("sha3_512") << Hash::Sha3_512 << Algorithm::Sha3_512;
        QTest::newRow("whirlpool") << Hash::Whirlpool << Algorithm::Whirlpool;
    }

    // The algorithms PEA also uses: the same bytes as its tags (CRC64 as
    // pea shows it, low word first).
    void pathsHashedLikeVolumeTags()
    {
        QFETCH(Hash, algorithm);
        QFETCH(Algorithm, tag);
        QByteArray data;
        for (int i = 0; i < 200000; ++i)
            data += char(i * 31);
        Checksum checksum(tag);
        checksum.update(data);
        const QString expected = QString::fromLatin1(checksum.final().toHex());
        QCOMPARE(hash(file(QStringLiteral("big"), data), algorithm), expected);
        QCOMPARE(hash(file(QStringLiteral("big"), data), algorithm, HashFormat::LsbHex), expected);
    }

    void ed2kOverChunks()
    {
        // eDonkey hashes the chunks' MD4s; when the size is a multiple of
        // the chunk, eMule adds the MD4 of nothing, and pea shows both.
        constexpr int chunk = 9728000;
        QByteArray data(chunk, 'a');
        QCOMPARE(hash(file(QStringLiteral("chunk"), data), Hash::Ed2k),
                 QString::fromLatin1(md4(data).toHex()) + QStringLiteral(" / eMule: ")
                     + QString::fromLatin1(md4(md4(data) + md4(QByteArray())).toHex()));
        data += 'b';
        QCOMPARE(hash(file(QStringLiteral("chunk1"), data), Hash::Ed2k),
                 QString::fromLatin1(md4(md4(data.left(chunk)) + md4("b")).toHex()));
    }

    void severalAtOnceInTheOrderAsked()
    {
        QString error;
        const std::optional<QStringList> values =
            hashFile(file(QStringLiteral("nine"), "123456789"), {Hash::Sha1, Hash::Crc32}, HashFormat::Hex, {}, &error);
        QVERIFY(values);
        QCOMPARE(*values, (QStringList{"f7c3bc1d808e04732adf679965ccc34ca7ae3441", "cbf43926"}));
    }

    void emptyAndUnreadableFiles()
    {
        QCOMPARE(hash(file(QStringLiteral("empty"), QByteArray()), Hash::Crc32), QStringLiteral("00000000"));
        QVERIFY(hash(m_dir.filePath(QStringLiteral("none")), Hash::Crc32).startsWith(QStringLiteral("error: ")));
    }

    void stopping()
    {
        QString error;
        const std::optional<QStringList> values =
            hashFile(file(QStringLiteral("long"), QByteArray(300000, 'x')), {Hash::Sha256}, HashFormat::Hex,
                     [](qint64 done, qint64) { return done == 0; }, &error);
        QVERIFY(!values);
        QVERIFY(error.isEmpty()); // Stopped, not failed.
    }

    void compares_data()
    {
        QTest::addColumn<QByteArray>("a");
        QTest::addColumn<QByteArray>("b");
        QTest::addColumn<qint64>("differences");
        QTest::addColumn<qint64>("first");
        QTest::newRow("same") << QByteArray("hello") << QByteArray("hello") << qint64(0) << qint64(-1);
        QTest::newRow("two bytes") << QByteArray("hello") << QByteArray("jelly") << qint64(2) << qint64(0);
        QTest::newRow("longer, same start") << QByteArray("hello") << QByteArray("hello!") << qint64(0) << qint64(-1);
        QTest::newRow("longer, differing") << QByteArray("hellx") << QByteArray("hello!") << qint64(1) << qint64(4);
        QByteArray big(200000, 'a');
        QByteArray other = big;
        other[150000] = 'b';
        QTest::newRow("past the first buffer") << big << other << qint64(1) << qint64(150000);
    }

    void compares()
    {
        QFETCH(QByteArray, a);
        QFETCH(QByteArray, b);
        QFETCH(qint64, differences);
        QFETCH(qint64, first);
        const CompareResult result = compareFiles(file(QStringLiteral("a"), a), file(QStringLiteral("b"), b), {});
        QVERIFY2(result.error.isEmpty(), qPrintable(result.error));
        QCOMPARE(result.sizeA, a.size());
        QCOMPARE(result.sizeB, b.size());
        QCOMPARE(result.differences, differences);
        QCOMPARE(result.firstDifference, first);
        QCOMPARE(result.identical(), a == b);
    }

    void compareCountsUpTo10000()
    {
        // pea stops counting at 10000 different bytes.
        const CompareResult result = compareFiles(file(QStringLiteral("a"), QByteArray(50000, 'a')),
                                                  file(QStringLiteral("b"), QByteArray(50000, 'b')), {});
        QCOMPARE(result.differences, 10000);
        QVERIFY(result.countStopped);
        QVERIFY(!result.identical());
    }

    void compareReportsUnreadableFiles()
    {
        const CompareResult result =
            compareFiles(file(QStringLiteral("a"), "x"), m_dir.filePath(QStringLiteral("none")), {});
        QVERIFY(!result.error.isEmpty());
        QVERIFY(!result.identical());
    }
};

QTEST_GUILESS_MAIN(TestFileHash)
#include "tst_filehash.moc"
