// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for PEA's check algorithms
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "pea/Checksum.h"

#include <QTest>

using namespace ceazip::pea;

class TestChecksum : public QObject
{
    Q_OBJECT

private slots:
    void checkValues_data()
    {
        QTest::addColumn<int>("code");
        QTest::addColumn<QString>("name");
        QTest::addColumn<QByteArray>("tag"); // Of "123456789", as PEA stores it.
        auto row = [](Algorithm algorithm, const char *name, const char *hex) {
            QTest::newRow(name) << int(algorithm) << QString::fromLatin1(name)
                                << QByteArray::fromHex(hex);
        };
        row(Algorithm::None, "NOALGO", "");
        // Little-endian, as PeaZip's longint2bytebuf.
        row(Algorithm::Adler32, "ADLER32", "de011e09");
        row(Algorithm::Crc32, "CRC32", "2639f4cb");
        // CRC-64/WE (Ehrhardt's crc64.pas), low 32 bits first.
        row(Algorithm::Crc64, "CRC64", "0af0a4f1e359ec62");
        row(Algorithm::Md5, "MD5", "25f9e794323b453885f5181f1b624d0b");
        row(Algorithm::Ripemd160, "RIPEMD160", "d3d0379126c1e5e0ba70ad6e5e53ff6aeab9f4fa");
        row(Algorithm::Sha1, "SHA1", "f7c3bc1d808e04732adf679965ccc34ca7ae3441");
        row(Algorithm::Sha256, "SHA256",
            "15e2b0d3c33891ebb0f1ef609ec419420c20e320ce94c65fbc8c3312448eb225");
        row(Algorithm::Sha3_256, "SHA3_256",
            "87cd084d190e436f147322b90e7384f6a8e0676c99d21ef519ea718e51d45f9c");
        row(Algorithm::Blake2s, "BLAKE2S",
            "7acc2dd21a2909140507f37396acce906864b5f118dfa766b107962b7a82a0d4");
    }

    void checkValues()
    {
        QFETCH(int, code);
        QFETCH(QString, name);
        QFETCH(QByteArray, tag);
        const std::optional<Algorithm> algorithm = algorithmFromCode(quint8(code));
        QVERIFY(algorithm);
        QCOMPARE(algorithmName(*algorithm), name);
        QCOMPARE(tagSize(*algorithm), tag.size());
        Checksum checksum(*algorithm);
        // In pieces, as the reader feeds it.
        checksum.update(QByteArrayLiteral("1234"));
        checksum.update(QByteArrayLiteral("56789"));
        QCOMPARE(checksum.final().toHex(), tag.toHex());
    }

    void tagSizes()
    {
        QCOMPARE(tagSize(Algorithm::Sha512), 64);
        QCOMPARE(tagSize(Algorithm::Whirlpool), 64);
        QCOMPARE(tagSize(Algorithm::Sha3_512), 64);
        QCOMPARE(tagSize(Algorithm::Blake2b), 64);
        QCOMPARE(algorithmName(Algorithm::Whirlpool), QStringLiteral("WHIRLPOOL"));
        QCOMPARE(algorithmName(Algorithm::Blake2b), QStringLiteral("BLAKE2B"));
    }

    void otherCodesAreNotChecks()
    {
        // 0x41 is EAX256: encryption, not a check algorithm.
        QVERIFY(!algorithmFromCode(0x41));
        QVERIFY(!algorithmFromCode(0x04));
        QVERIFY(!algorithmFromCode(0x1A));
    }
};

QTEST_GUILESS_MAIN(TestChecksum)
#include "tst_checksum.moc"
