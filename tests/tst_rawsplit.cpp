// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for raw file split and join (PeaZip's RFS and RFJ), with
// PeaZip's own pea where it is installed
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "pea/Checksum.h"
#include "pea/RawSplit.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

using namespace ceazip::pea;

namespace {

QByteArray readFile(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

bool writeFile(const QString &path, const QByteArray &contents)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

QByteArray noise(int size, quint32 seed = 2463534242u)
{
    QByteArray bytes(size, Qt::Uninitialized);
    quint32 x = seed;
    for (char &c : bytes) {
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        c = char(x);
    }
    return bytes;
}

QByteArray tag(Algorithm algorithm, const QByteArray &data)
{
    Checksum checksum(algorithm);
    checksum.update(data);
    return checksum.final();
}

QList<Algorithm> allAlgorithms()
{
    return {Algorithm::None,      Algorithm::Adler32,  Algorithm::Crc32,    Algorithm::Crc64,   Algorithm::Md5,
            Algorithm::Ripemd160, Algorithm::Sha1,     Algorithm::Sha256,   Algorithm::Sha512,  Algorithm::Whirlpool,
            Algorithm::Sha3_256,  Algorithm::Sha3_512, Algorithm::Blake2s,  Algorithm::Blake2b};
}

QString peazip()
{
    return QStandardPaths::findExecutable(QStringLiteral("pea"));
}

int runPeazip(const QStringList &arguments)
{
    QProcess pea;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
    pea.setProcessEnvironment(env);
    pea.start(peazip(), arguments);
    if (!pea.waitForFinished(60000)) {
        pea.kill();
        pea.waitForFinished();
        return -1;
    }
    return pea.exitStatus() == QProcess::NormalExit ? pea.exitCode() : -1;
}

} // namespace

class TestRawSplit : public QObject
{
    Q_OBJECT

    QTemporaryDir m_dir;

    QString path(const QString &name) const { return m_dir.filePath(name); }

    // A new folder for one test.
    QString folder(const QString &name) const
    {
        const QString made = path(name);
        QDir(made).removeRecursively();
        QDir().mkpath(made);
        return made;
    }

private slots:
    void volumeNames()
    {
        QCOMPARE(rawVolumeName(QStringLiteral("/a/b.iso"), 1), QStringLiteral("/a/b.iso.001"));
        QCOMPARE(rawVolumeName(QStringLiteral("b"), 10), QStringLiteral("b.010"));
        QCOMPARE(rawVolumeName(QStringLiteral("b"), 999), QStringLiteral("b.999"));
        QCOMPARE(rawVolumeName(QStringLiteral("b"), 1000), QStringLiteral("b.1000"));
    }

    void splitsIntoVolumes()
    {
        const QString dir = folder(QStringLiteral("split"));
        const QByteArray data = noise(2500);
        QVERIFY(writeFile(dir + QStringLiteral("/in.bin"), data));
        SplitOptions options;
        options.input = dir + QStringLiteral("/in.bin");
        options.output = dir + QStringLiteral("/out/part");
        QDir().mkpath(dir + QStringLiteral("/out"));
        options.volumeSize = 1000;
        options.algorithm = Algorithm::Crc32;
        const SplitResult result = splitFile(options);
        QVERIFY2(result.ok(), qPrintable(result.error));
        QCOMPARE(result.volumes,
                 (QStringList{dir + "/out/part.001", dir + "/out/part.002", dir + "/out/part.003"}));
        QCOMPARE(readFile(dir + QStringLiteral("/out/part.001")), data.left(1000));
        QCOMPARE(readFile(dir + QStringLiteral("/out/part.002")), data.mid(1000, 1000));
        QCOMPARE(readFile(dir + QStringLiteral("/out/part.003")), data.mid(2000));
        // rfs_create_checkfile_hdr: "rfs", the algorithm's code, then each
        // volume's tag.
        QCOMPARE(result.checkFile, dir + QStringLiteral("/out/part.check"));
        QCOMPARE(readFile(result.checkFile),
                 QByteArray("rfs\x02") + tag(Algorithm::Crc32, data.left(1000))
                     + tag(Algorithm::Crc32, data.mid(1000, 1000)) + tag(Algorithm::Crc32, data.mid(2000)));
        QCOMPARE(result.tags.size(), 3);
    }

    void exactMultipleMakesNoEmptyVolume()
    {
        const QString dir = folder(QStringLiteral("exact"));
        QVERIFY(writeFile(dir + QStringLiteral("/in.bin"), noise(2000)));
        SplitOptions options;
        options.input = dir + QStringLiteral("/in.bin");
        options.output = dir + QStringLiteral("/in.bin");
        options.volumeSize = 1000;
        const SplitResult result = splitFile(options);
        QVERIFY2(result.ok(), qPrintable(result.error));
        QCOMPARE(result.volumes.size(), 2);
        QVERIFY(!QFileInfo::exists(dir + QStringLiteral("/in.bin.003")));
    }

    void bigOrZeroVolumeSizeMakesOneVolume_data()
    {
        QTest::addColumn<qint64>("volumeSize");
        QTest::newRow("zero") << qint64(0);
        QTest::newRow("bigger than the file") << qint64(1 << 20);
    }

    void bigOrZeroVolumeSizeMakesOneVolume()
    {
        QFETCH(qint64, volumeSize);
        const QString dir = folder(QStringLiteral("one"));
        QVERIFY(writeFile(dir + QStringLiteral("/in.bin"), noise(1500)));
        SplitOptions options;
        options.input = dir + QStringLiteral("/in.bin");
        options.output = dir + QStringLiteral("/in.bin");
        options.volumeSize = volumeSize;
        const SplitResult result = splitFile(options);
        QVERIFY2(result.ok(), qPrintable(result.error));
        QCOMPARE(result.volumes, QStringList{dir + QStringLiteral("/in.bin.001")});
        QCOMPARE(readFile(result.volumes.first()), noise(1500));
    }

    void noCheckMeansNoCheckFile()
    {
        const QString dir = folder(QStringLiteral("noalgo"));
        QVERIFY(writeFile(dir + QStringLiteral("/in.bin"), noise(100)));
        SplitOptions options;
        options.input = dir + QStringLiteral("/in.bin");
        options.output = dir + QStringLiteral("/in.bin");
        options.volumeSize = 60;
        options.algorithm = Algorithm::None;
        const SplitResult result = splitFile(options);
        QVERIFY2(result.ok(), qPrintable(result.error));
        QCOMPARE(result.volumes.size(), 2);
        QVERIFY(result.checkFile.isEmpty());
        QVERIFY(!QFileInfo::exists(dir + QStringLiteral("/in.bin.check")));
    }

    void emptyOrMissingInputIsRefused_data()
    {
        QTest::addColumn<bool>("exists");
        QTest::newRow("empty") << true;
        QTest::newRow("missing") << false;
    }

    void emptyOrMissingInputIsRefused()
    {
        QFETCH(bool, exists);
        const QString dir = folder(QStringLiteral("empty"));
        if (exists)
            QVERIFY(writeFile(dir + QStringLiteral("/in.bin"), QByteArray()));
        SplitOptions options;
        options.input = dir + QStringLiteral("/in.bin");
        options.output = dir + QStringLiteral("/in.bin");
        options.volumeSize = 10;
        const SplitResult result = splitFile(options);
        QVERIFY(!result.ok());
        QVERIFY(!result.error.isEmpty());
        QVERIFY(result.volumes.isEmpty());
        QVERIFY(!QFileInfo::exists(dir + QStringLiteral("/in.bin.001")));
    }

    void existingFilesAreNotOverwritten_data()
    {
        QTest::addColumn<QString>("taken");
        QTest::newRow("a later volume") << QStringLiteral("in.bin.002");
        QTest::newRow("the check file") << QStringLiteral("in.bin.check");
    }

    void existingFilesAreNotOverwritten()
    {
        QFETCH(QString, taken);
        const QString dir = folder(QStringLiteral("taken"));
        QVERIFY(writeFile(dir + QStringLiteral("/in.bin"), noise(300)));
        QVERIFY(writeFile(dir + QLatin1Char('/') + taken, "mine"));
        SplitOptions options;
        options.input = dir + QStringLiteral("/in.bin");
        options.output = dir + QStringLiteral("/in.bin");
        options.volumeSize = 100;
        const SplitResult result = splitFile(options);
        QVERIFY(!result.ok());
        QCOMPARE(readFile(dir + QLatin1Char('/') + taken), QByteArray("mine"));
        // Nothing of its own is left behind.
        QCOMPARE(QDir(dir).entryList(QDir::Files, QDir::Name), (QStringList{"in.bin", taken}));
    }

    void stoppedSplitLeavesNothing()
    {
        const QString dir = folder(QStringLiteral("stop-split"));
        QVERIFY(writeFile(dir + QStringLiteral("/in.bin"), noise(500000)));
        SplitOptions options;
        options.input = dir + QStringLiteral("/in.bin");
        options.output = dir + QStringLiteral("/in.bin");
        options.volumeSize = 100000;
        options.progress = [](qint64 done, qint64) { return done < 200000; };
        const SplitResult result = splitFile(options);
        QVERIFY(result.stopped);
        QVERIFY(!result.ok());
        QCOMPARE(QDir(dir).entryList(QDir::Files), QStringList{"in.bin"});
    }

    void joinsWhatItSplit_data()
    {
        QTest::addColumn<Algorithm>("algorithm");
        for (Algorithm algorithm : allAlgorithms())
            QTest::newRow(qPrintable(algorithmName(algorithm))) << algorithm;
    }

    void joinsWhatItSplit()
    {
        QFETCH(Algorithm, algorithm);
        const QString dir = folder(QStringLiteral("round"));
        const QByteArray data = noise(70000, 7);
        QVERIFY(writeFile(dir + QStringLiteral("/data.iso"), data));
        SplitOptions split;
        split.input = dir + QStringLiteral("/data.iso");
        split.output = dir + QStringLiteral("/vol/data.iso");
        QDir().mkpath(dir + QStringLiteral("/vol"));
        split.volumeSize = 30000;
        split.algorithm = algorithm;
        const SplitResult made = splitFile(split);
        QVERIFY2(made.ok(), qPrintable(made.error));
        QCOMPARE(made.volumes.size(), 3);

        JoinOptions join;
        join.firstVolume = made.volumes.first();
        join.output = dir + QStringLiteral("/joined.iso");
        const JoinResult result = joinFile(join);
        QVERIFY2(result.ok(), qPrintable(result.error));
        QCOMPARE(result.output, dir + QStringLiteral("/joined.iso"));
        QCOMPARE(result.volumes, 3);
        QCOMPARE(result.algorithm, algorithm);
        QVERIFY(result.badVolumes.isEmpty());
        QCOMPARE(readFile(result.output), data);
    }

    void joinFindsDamagedVolumes()
    {
        const QString dir = folder(QStringLiteral("damaged"));
        QVERIFY(writeFile(dir + QStringLiteral("/in.bin"), noise(3000)));
        SplitOptions split;
        split.input = dir + QStringLiteral("/in.bin");
        split.output = dir + QStringLiteral("/in.bin");
        split.volumeSize = 1000;
        split.algorithm = Algorithm::Sha256;
        QVERIFY(splitFile(split).ok());
        QByteArray second = readFile(dir + QStringLiteral("/in.bin.002"));
        second[500] = char(second.at(500) ^ 1);
        QVERIFY(writeFile(dir + QStringLiteral("/in.bin.002"), second));

        JoinOptions join;
        join.firstVolume = dir + QStringLiteral("/in.bin.001");
        join.output = dir + QStringLiteral("/joined.bin");
        const JoinResult result = joinFile(join);
        QVERIFY(!result.ok());
        QCOMPARE(result.badVolumes, QList<int>{2});
        QVERIFY(result.error.isEmpty());
        // What was joined is kept, as PeaZip does: it is all there is.
        QCOMPARE(QFileInfo(result.output).size(), 3000);
    }

    void joinReportsMissingVolumes_data()
    {
        QTest::addColumn<Algorithm>("algorithm");
        QTest::addColumn<QString>("removed");
        QTest::addColumn<QList<int>>("missing");
        QTest::newRow("middle, checked") << Algorithm::Crc32 << "f.003" << QList<int>{3};
        QTest::newRow("last, checked") << Algorithm::Crc32 << "f.005" << QList<int>{5};
        QTest::newRow("middle, unchecked") << Algorithm::None << "f.003" << QList<int>{3};
    }

    void joinReportsMissingVolumes()
    {
        QFETCH(Algorithm, algorithm);
        QFETCH(QString, removed);
        QFETCH(QList<int>, missing);
        const QString dir = folder(QStringLiteral("missing"));
        QVERIFY(writeFile(dir + QStringLiteral("/f"), noise(5000)));
        SplitOptions split;
        split.input = dir + QStringLiteral("/f");
        split.output = dir + QStringLiteral("/f");
        split.volumeSize = 1000;
        split.algorithm = algorithm;
        QVERIFY(splitFile(split).ok());
        QVERIFY(QFile::remove(dir + QLatin1Char('/') + removed));
        JoinOptions join;
        join.firstVolume = dir + QStringLiteral("/f.001");
        join.output = dir + QStringLiteral("/joined");
        const JoinResult result = joinFile(join);
        QVERIFY(!result.ok());
        QCOMPARE(result.missingVolumes, missing);
    }

    // Review finding: volumes were looked for with a wildcard pattern, so
    // a name with '[' (or a hidden one) found none after a gap, and the
    // cut-off file was reported whole.
    void joinFindsGapsInAnyName_data()
    {
        QTest::addColumn<QString>("name");
        QTest::newRow("brackets") << QStringLiteral("Movie [1080p].mkv");
        QTest::newRow("hidden") << QStringLiteral(".hidden.bin");
        // Wildcards match themselves too: this one guards the comparison,
        // it did not fail before.
        QTest::newRow("star") << QStringLiteral("a*b?.bin");
    }

    void joinFindsGapsInAnyName()
    {
        QFETCH(QString, name);
        const QString dir = folder(QStringLiteral("gap-%1").arg(QTest::currentDataTag()));
        QVERIFY(writeFile(dir + QLatin1Char('/') + name, noise(5000)));
        SplitOptions split;
        split.input = dir + QLatin1Char('/') + name;
        split.output = split.input;
        split.volumeSize = 1000;
        split.algorithm = Algorithm::None;
        QVERIFY(splitFile(split).ok());
        QVERIFY(QFile::remove(split.input + QStringLiteral(".002")));
        JoinOptions join;
        join.firstVolume = split.input + QStringLiteral(".001");
        join.output = dir + QStringLiteral("/joined");
        const JoinResult result = joinFile(join);
        QVERIFY(!result.ok());
        QCOMPARE(result.missingVolumes, QList<int>{2});
    }

    // Review finding: a check file left from an earlier split was read
    // with volumes made without one, every volume "wrong". Taken, as any
    // other name.
    void staleCheckFileIsNotLeftWithNewVolumes()
    {
        const QString dir = folder(QStringLiteral("stale"));
        QVERIFY(writeFile(dir + QStringLiteral("/r"), noise(3000)));
        QVERIFY(writeFile(dir + QStringLiteral("/r.check"), "old"));
        SplitOptions split;
        split.input = dir + QStringLiteral("/r");
        split.output = split.input;
        split.volumeSize = 1000;
        split.algorithm = Algorithm::None;
        const SplitResult result = splitFile(split);
        QVERIFY(!result.ok());
        QVERIFY(!QFileInfo::exists(dir + QStringLiteral("/r.001")));
    }

    void joinWithoutCheckFileJustJoins()
    {
        const QString dir = folder(QStringLiteral("nocheck"));
        QVERIFY(writeFile(dir + QStringLiteral("/f.001"), "abc"));
        QVERIFY(writeFile(dir + QStringLiteral("/f.002"), "def"));
        JoinOptions join;
        join.firstVolume = dir + QStringLiteral("/f.001");
        join.output = dir + QStringLiteral("/f");
        const JoinResult result = joinFile(join);
        QVERIFY2(result.ok(), qPrintable(result.error));
        QCOMPARE(result.algorithm, Algorithm::None);
        QCOMPARE(result.volumes, 2);
        QCOMPARE(readFile(dir + QStringLiteral("/f")), QByteArray("abcdef"));
    }

    void joinTakesAFreeName()
    {
        const QString dir = folder(QStringLiteral("free"));
        QVERIFY(writeFile(dir + QStringLiteral("/f.txt.001"), "abc"));
        QVERIFY(writeFile(dir + QStringLiteral("/f.txt"), "mine"));
        JoinOptions join;
        join.firstVolume = dir + QStringLiteral("/f.txt.001");
        join.output = dir + QStringLiteral("/f.txt");
        const JoinResult result = joinFile(join);
        QVERIFY2(result.ok(), qPrintable(result.error));
        QCOMPARE(result.output, dir + QStringLiteral("/f - 1.txt"));
        QCOMPARE(readFile(dir + QStringLiteral("/f.txt")), QByteArray("mine"));
        QCOMPARE(readFile(result.output), QByteArray("abc"));
    }

    void joinNeedsTheFirstVolume()
    {
        const QString dir = folder(QStringLiteral("first"));
        QVERIFY(writeFile(dir + QStringLiteral("/f.002"), "abc"));
        JoinOptions join;
        join.firstVolume = dir + QStringLiteral("/f.002");
        join.output = dir + QStringLiteral("/f");
        const JoinResult result = joinFile(join);
        QVERIFY(!result.ok());
        QVERIFY(!result.error.isEmpty());
        QVERIFY(!QFileInfo::exists(dir + QStringLiteral("/f")));
    }

    void stoppedJoinLeavesNothing()
    {
        const QString dir = folder(QStringLiteral("stop-join"));
        QVERIFY(writeFile(dir + QStringLiteral("/in.bin"), noise(500000)));
        SplitOptions split;
        split.input = dir + QStringLiteral("/in.bin");
        split.output = dir + QStringLiteral("/in.bin");
        split.volumeSize = 100000;
        QVERIFY(splitFile(split).ok());
        JoinOptions join;
        join.firstVolume = dir + QStringLiteral("/in.bin.001");
        join.output = dir + QStringLiteral("/joined.bin");
        join.progress = [](qint64 done, qint64) { return done < 200000; };
        const JoinResult result = joinFile(join);
        QVERIFY(result.stopped);
        QVERIFY(!QFileInfo::exists(dir + QStringLiteral("/joined.bin")));
    }

    void peazipJoinsWhatCeaZipSplit_data() { joinsWhatItSplit_data(); }

    void peazipJoinsWhatCeaZipSplit()
    {
        if (peazip().isEmpty())
            QSKIP("PeaZip's pea is not installed");
        QFETCH(Algorithm, algorithm);
        const QString dir = folder(QStringLiteral("to-peazip"));
        const QByteArray data = noise(5000, 11);
        QVERIFY(writeFile(dir + QStringLiteral("/in.bin"), data));
        SplitOptions split;
        split.input = dir + QStringLiteral("/in.bin");
        split.output = dir + QStringLiteral("/v");
        split.volumeSize = 2000;
        split.algorithm = algorithm;
        QVERIFY(splitFile(split).ok());
        QCOMPARE(runPeazip({QStringLiteral("RFJ"), dir + QStringLiteral("/v.001"), QStringLiteral("BATCH"),
                            dir + QStringLiteral("/joined")}),
                 0);
        QCOMPARE(readFile(dir + QStringLiteral("/joined")), data);
    }

    void joinsWhatPeazipSplit_data() { joinsWhatItSplit_data(); }

    void joinsWhatPeazipSplit()
    {
        if (peazip().isEmpty())
            QSKIP("PeaZip's pea is not installed");
        QFETCH(Algorithm, algorithm);
        const QString dir = folder(QStringLiteral("from-peazip"));
        const QByteArray data = noise(5000, 13);
        QVERIFY(writeFile(dir + QStringLiteral("/in.bin"), data));
        QCOMPARE(runPeazip({QStringLiteral("RFS"), dir + QStringLiteral("/v"), QStringLiteral("2000"),
                            algorithmName(algorithm), QStringLiteral("BATCH"), dir + QStringLiteral("/in.bin")}),
                 0);
        // PeaZip and CeaZip write the same volumes and check file.
        SplitOptions split;
        split.input = dir + QStringLiteral("/in.bin");
        split.output = dir + QStringLiteral("/c");
        split.volumeSize = 2000;
        split.algorithm = algorithm;
        QVERIFY(splitFile(split).ok());
        for (const QString &suffix : {QStringLiteral(".001"), QStringLiteral(".002"), QStringLiteral(".003")})
            QCOMPARE(readFile(dir + QStringLiteral("/c") + suffix), readFile(dir + QStringLiteral("/v") + suffix));
        if (algorithm != Algorithm::None)
            QCOMPARE(readFile(dir + QStringLiteral("/c.check")), readFile(dir + QStringLiteral("/v.check")));

        JoinOptions join;
        join.firstVolume = dir + QStringLiteral("/v.001");
        join.output = dir + QStringLiteral("/joined");
        const JoinResult result = joinFile(join);
        QVERIFY2(result.ok(), qPrintable(result.error));
        QCOMPARE(result.algorithm, algorithm);
        QCOMPARE(readFile(result.output), data);
    }
};

QTEST_GUILESS_MAIN(TestRawSplit)
#include "tst_rawsplit.moc"
