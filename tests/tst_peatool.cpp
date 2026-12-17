// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for ceazip-pea, PeaZip's "pea UNPEA" command line
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "pea/PeaTool.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include <cstdio>

#include <sys/stat.h>
#include <unistd.h>

using namespace ceazip::pea;

namespace {

QString fixture(const QString &name)
{
    return QStringLiteral(CEAZIP_TEST_DATA_DIR "/pea/") + name;
}

QByteArray readFile(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

struct Run
{
    int exit = -1;
    QString out;
    QString err;
};

Run run(const QStringList &arguments, std::function<bool()> stop = {}, const QByteArray &input = {})
{
    Run result;
    PeaToolIo io;
    io.readPassword = [input] { return input; };
    io.out = [&result](const QString &text) { result.out += text; };
    io.err = [&result](const QString &text) { result.err += text; };
    io.stopRequested = stop ? stop : [] { return false; };
    result.exit = runPeaTool(arguments, io);
    return result;
}

QStringList unpea(const QString &archive, const QString &output,
                  const QString &mode = QStringLiteral("EXTRACT2DIR"))
{
    return {QStringLiteral("UNPEA"), archive, output, QStringLiteral("RESETDATE"),
            QStringLiteral("RESETATTR"), mode, QStringLiteral("INTERACTIVE")};
}

// Hidden work folders (".UNPEA...") left in folder.
void writeTo(const QString &path, const QByteArray &contents)
{
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write(contents), contents.size());
}

QStringList leftovers(const QString &folder)
{
    return QDir(folder).entryList({QStringLiteral(".UNPEA*")}, QDir::AllEntries | QDir::Hidden);
}

} // namespace

class TestPeaTool : public QObject
{
    Q_OBJECT

private slots:
    void extractsToTheFolderGiven()
    {
        QTemporaryDir dir;
        const Run result = run(unpea(fixture(QStringLiteral("algo-SHA256.pea")), dir.filePath(QStringLiteral("result"))));
        QCOMPARE(result.exit, int(PeaToolOk));
        QCOMPARE(readFile(dir.filePath(QStringLiteral("result/in/a.txt"))), QByteArray("hello\n"));
        QVERIFY2(result.out.contains(QStringLiteral("Everything is OK")), qPrintable(result.out));
        QVERIFY2(result.err.contains(QStringLiteral("100%")), qPrintable(result.err));
        QVERIFY(leftovers(dir.path()).isEmpty());
        // As any folder made there, not private as its work folder was.
        QVERIFY(QDir(dir.path()).mkdir(QStringLiteral("plain")));
        QCOMPARE(QFileInfo(dir.filePath(QStringLiteral("result"))).permissions(),
                 QFileInfo(dir.filePath(QStringLiteral("plain"))).permissions());
    }

    void takenNameGetsANumber()
    {
        // getactualname: "result - 1", as PeaZip.
        QTemporaryDir dir;
        QVERIFY(QDir().mkpath(dir.filePath(QStringLiteral("result"))));
        const Run result = run(unpea(fixture(QStringLiteral("algo-CRC32.pea")), dir.filePath(QStringLiteral("result"))));
        QCOMPARE(result.exit, int(PeaToolOk));
        QVERIFY(QFileInfo(dir.filePath(QStringLiteral("result - 1/in/a.txt"))).isFile());
        QVERIFY2(result.out.contains(dir.filePath(QStringLiteral("result - 1"))), qPrintable(result.out));
    }

    void autonameUsesTheArchiveName()
    {
        QTemporaryDir dir;
        for (int n = 1; n <= 9; ++n) {
            const QString name = QStringLiteral("split.%1.pea").arg(n, 6, 10, QLatin1Char('0'));
            QVERIFY(QFile::copy(fixture(name), dir.filePath(name)));
        }
        const Run result = run(unpea(dir.filePath(QStringLiteral("split.000001.pea")), QStringLiteral("AUTONAME")));
        QCOMPARE(result.exit, int(PeaToolOk));
        QCOMPARE(readFile(dir.filePath(QStringLiteral("split/in/dir/b.txt"))), QByteArray("world\n"));
    }

    void testWritesNothing_data()
    {
        QTest::addColumn<QString>("mode");
        QTest::newRow("interactive") << QStringLiteral("EXTRACT2TEST");
        QTest::newRow("batch") << QStringLiteral("EXTRACT2TESTB");
    }

    void testWritesNothing()
    {
        QFETCH(QString, mode);
        QTemporaryDir dir;
        const Run result = run(unpea(fixture(QStringLiteral("best.pea")), dir.filePath(QStringLiteral("result")), mode));
        QCOMPARE(result.exit, int(PeaToolOk));
        QVERIFY2(result.out.contains(QStringLiteral("Everything is OK")), qPrintable(result.out));
        QVERIFY(QDir(dir.path()).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot).isEmpty());
    }

    void damageRemovesTheOutput()
    {
        // unpea clears its output when anything checked fails.
        QTemporaryDir dir;
        QByteArray bytes = readFile(fixture(QStringLiteral("store.pea")));
        bytes[bytes.indexOf("hello\n")] = 'j';
        const QString damaged = dir.filePath(QStringLiteral("damaged.pea"));
        QFile file(damaged);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(bytes);
        file.close();
        const Run result = run(unpea(damaged, dir.filePath(QStringLiteral("result"))));
        QCOMPARE(result.exit, int(PeaToolError));
        QVERIFY(!QFileInfo::exists(dir.filePath(QStringLiteral("result"))));
        QVERIFY(leftovers(dir.path()).isEmpty());
        QVERIFY2(result.out.contains(QStringLiteral("in0/a.txt")), qPrintable(result.out));
        QVERIFY2(result.out.contains(QStringLiteral("wrong")), qPrintable(result.out));
    }

    void encryptedNeedsAPassword()
    {
        QTemporaryDir dir;
        const Run result = run(unpea(fixture(QStringLiteral("eax256.pea")), dir.filePath(QStringLiteral("result"))));
        QCOMPARE(result.exit, int(PeaToolError));
        QVERIFY2(result.out.contains(QStringLiteral("needs a password")), qPrintable(result.out));
        QVERIFY(QDir(dir.path()).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot).isEmpty());
    }

    void passwordFromStandardInput()
    {
        // Not on the command line, where other users can read it.
        QTemporaryDir dir;
        QStringList arguments = unpea(fixture(QStringLiteral("triats.pea")), dir.filePath(QStringLiteral("result")));
        arguments.last() = QStringLiteral("STDIN");
        arguments << QStringLiteral("NOKEYFILE");
        const Run result = run(arguments, {}, "pw");
        QCOMPARE(result.exit, int(PeaToolOk));
        QCOMPARE(readFile(dir.filePath(QStringLiteral("result/in0/a.txt"))), QByteArray("hello\n"));
        QVERIFY2(result.out.contains(QStringLiteral("TRIATS")), qPrintable(result.out));
    }

    void wrongPasswordIsAnError()
    {
        QTemporaryDir dir;
        QStringList arguments = unpea(fixture(QStringLiteral("triats.pea")), dir.filePath(QStringLiteral("result")));
        arguments.last() = QStringLiteral("STDIN");
        arguments << QStringLiteral("NOKEYFILE");
        const Run result = run(arguments, {}, "pW");
        QCOMPARE(result.exit, int(PeaToolError));
        QVERIFY2(result.out.contains(QStringLiteral("Wrong password")), qPrintable(result.out));
        QVERIFY(QDir(dir.path()).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot).isEmpty());
    }

    void stopLeavesNothing()
    {
        QTemporaryDir dir;
        const Run result = run(unpea(fixture(QStringLiteral("algo-SHA256.pea")), dir.filePath(QStringLiteral("result"))),
                               [] { return true; });
        QCOMPARE(result.exit, int(PeaToolStopped));
        QVERIFY(QDir(dir.path()).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot).isEmpty());
    }

    void batchTakesPasswordAndKeyfile()
    {
        QTemporaryDir dir;
        QStringList arguments = unpea(fixture(QStringLiteral("algo-CRC32.pea")), dir.filePath(QStringLiteral("r")));
        arguments.last() = QStringLiteral("BATCH");
        QCOMPARE(run(arguments).exit, int(PeaToolUsage));
        arguments << QStringLiteral("default") << QStringLiteral("NOKEYFILE");
        QCOMPARE(run(arguments).exit, int(PeaToolOk));

        QStringList locked = unpea(fixture(QStringLiteral("keyfile.pea")), dir.filePath(QStringLiteral("k")),
                                   QStringLiteral("EXTRACT2TEST"));
        locked.last() = QStringLiteral("BATCH");
        locked << QStringLiteral("pw") << fixture(QStringLiteral("keyfile.key"));
        const Run result = run(locked);
        QVERIFY2(result.exit == PeaToolOk, qPrintable(result.out));
        locked.last() = QStringLiteral("NOKEYFILE");
        QCOMPARE(run(locked).exit, int(PeaToolError));
        // STDIN takes the keyfile after it.
        locked.removeLast();
        locked.removeLast();
        locked.last() = QStringLiteral("STDIN");
        QCOMPARE(run(locked, {}, "pw").exit, int(PeaToolUsage));
        locked << fixture(QStringLiteral("keyfile.key"));
        QCOMPARE(run(locked, {}, "pw").exit, int(PeaToolOk));
    }

    void peaCreatesWhatUnpeaReads()
    {
        QTemporaryDir dir;
        const QString source = dir.filePath(QStringLiteral("src"));
        QVERIFY(QDir().mkpath(source + QStringLiteral("/sub")));
        writeTo(source + QStringLiteral("/a.txt"), "hello\n");
        writeTo(source + QStringLiteral("/sub/b.txt"), "world\n");
        const QString archive = dir.filePath(QStringLiteral("made"));
        Run result = run({QStringLiteral("PEA"), archive, QStringLiteral("0"), QStringLiteral("PCOMPRESS2"),
                          QStringLiteral("CRC32"), QStringLiteral("CRC64"), QStringLiteral("SHA256"),
                          QStringLiteral("BATCH"), QStringLiteral("FROMCL"), source});
        QVERIFY2(result.exit == PeaToolOk, qPrintable(result.out));
        QVERIFY2(result.out.contains(QStringLiteral("Everything is OK")), qPrintable(result.out));
        QVERIFY(QFileInfo(archive + QStringLiteral(".pea")).isFile());
        result = run(unpea(archive + QStringLiteral(".pea"), dir.filePath(QStringLiteral("out"))));
        QVERIFY2(result.exit == PeaToolOk, qPrintable(result.out));
        QCOMPARE(readFile(dir.filePath(QStringLiteral("out/src/sub/b.txt"))), QByteArray("world\n"));
    }

    void peaEncryptsWithPasswordFromStandardInput()
    {
        QTemporaryDir dir;
        writeTo(dir.filePath(QStringLiteral("a.txt")), "secret\n");
        const QString archive = dir.filePath(QStringLiteral("locked"));
        Run result = run({QStringLiteral("PEA"), archive, QStringLiteral("0"), QStringLiteral("PCOMPRESS1"),
                          QStringLiteral("CRC32"), QStringLiteral("CRC32"), QStringLiteral("TRIATS"),
                          QStringLiteral("STDIN"), QStringLiteral("NOKEYFILE"), QStringLiteral("FROMCL"),
                          dir.filePath(QStringLiteral("a.txt"))},
                         {}, "pw");
        QVERIFY2(result.exit == PeaToolOk, qPrintable(result.out));
        QVERIFY(!readFile(archive + QStringLiteral(".pea")).contains("secret"));
        QStringList arguments = unpea(archive + QStringLiteral(".pea"), dir.filePath(QStringLiteral("out")));
        arguments.last() = QStringLiteral("STDIN");
        arguments << QStringLiteral("NOKEYFILE");
        result = run(arguments, {}, "pw");
        QVERIFY2(result.exit == PeaToolOk, qPrintable(result.out));
        QCOMPARE(readFile(dir.filePath(QStringLiteral("out/a.txt"))), QByteArray("secret\n"));

        // INTERACTIVE asks nothing: encrypting needs a password given.
        result = run({QStringLiteral("PEA"), dir.filePath(QStringLiteral("x")), QStringLiteral("0"),
                      QStringLiteral("PCOMPRESS1"), QStringLiteral("CRC32"), QStringLiteral("CRC32"),
                      QStringLiteral("EAX256"), QStringLiteral("INTERACTIVE"), QStringLiteral("FROMCL"),
                      dir.filePath(QStringLiteral("a.txt"))});
        QCOMPARE(result.exit, int(PeaToolUsage));
        QVERIFY(!QFileInfo::exists(dir.filePath(QStringLiteral("x.pea"))));
    }

    void peaSplitsIntoVolumes()
    {
        QTemporaryDir dir;
        QByteArray noise;
        for (int i = 0; i < 20000; ++i)
            noise += char((i * 7919) % 251);
        writeTo(dir.filePath(QStringLiteral("n.bin")), noise);
        const QString archive = dir.filePath(QStringLiteral("split"));
        const Run result = run({QStringLiteral("PEA"), archive, QStringLiteral("3000"), QStringLiteral("PCOMPRESS0"),
                                QStringLiteral("SHA256"), QStringLiteral("CRC32"), QStringLiteral("CRC32"),
                                QStringLiteral("BATCH"), QStringLiteral("FROMCL"), dir.filePath(QStringLiteral("n.bin"))});
        QVERIFY2(result.exit == PeaToolOk, qPrintable(result.out));
        QVERIFY(QFileInfo(archive + QStringLiteral(".000007.pea")).isFile());
        QCOMPARE(QFileInfo(archive + QStringLiteral(".000001.pea")).size(), 3000);
        QCOMPARE(run(unpea(archive + QStringLiteral(".000001.pea"), QStringLiteral("AUTONAME"),
                           QStringLiteral("EXTRACT2TEST")))
                     .exit,
                 int(PeaToolOk));
    }

    void peaAutonameAndFileList()
    {
        // AUTONAME: beside the first input, named after it; a free name if
        // taken. FROMFILE: one input per line.
        QTemporaryDir dir;
        QVERIFY(QDir().mkpath(dir.filePath(QStringLiteral("folder"))));
        writeTo(dir.filePath(QStringLiteral("folder/a.txt")), "a\n");
        writeTo(dir.filePath(QStringLiteral("list.txt")), dir.filePath(QStringLiteral("folder")).toUtf8() + "\n");
        const QStringList arguments{QStringLiteral("PEA"), QStringLiteral("AUTONAME"), QStringLiteral("0"),
                                    QStringLiteral("PCOMPRESS2"), QStringLiteral("CRC32"), QStringLiteral("CRC32"),
                                    QStringLiteral("CRC32"), QStringLiteral("BATCH"), QStringLiteral("FROMFILE"),
                                    dir.filePath(QStringLiteral("list.txt"))};
        QCOMPARE(run(arguments).exit, int(PeaToolOk));
        QVERIFY(QFileInfo(dir.filePath(QStringLiteral("folder.pea"))).isFile());
        const Run again = run(arguments);
        QCOMPARE(again.exit, int(PeaToolOk));
        QVERIFY(QFileInfo(dir.filePath(QStringLiteral("folder - 1.pea"))).isFile());
        QVERIFY2(again.out.contains(dir.filePath(QStringLiteral("folder - 1.pea"))), qPrintable(again.out));
    }

    void peaSkippedInputIsAWarning()
    {
        QTemporaryDir dir;
        writeTo(dir.filePath(QStringLiteral("a.txt")), "a\n");
        const Run result = run({QStringLiteral("PEA"), dir.filePath(QStringLiteral("w")), QStringLiteral("0"),
                                QStringLiteral("PCOMPRESS2"), QStringLiteral("CRC32"), QStringLiteral("CRC32"),
                                QStringLiteral("CRC32"), QStringLiteral("BATCH"), QStringLiteral("FROMCL"),
                                dir.filePath(QStringLiteral("a.txt")), dir.filePath(QStringLiteral("gone.txt"))});
        QCOMPARE(result.exit, int(PeaToolWarning));
        QVERIFY2(result.out.contains(QStringLiteral("gone.txt")), qPrintable(result.out));
        QVERIFY(QFileInfo(dir.filePath(QStringLiteral("w.pea"))).isFile());
    }

    void splitsAndJoins()
    {
        QTemporaryDir dir;
        QByteArray data;
        for (int i = 0; i < 3000; ++i)
            data += char(i * 7);
        writeTo(dir.filePath(QStringLiteral("in.bin")), data);
        Run split = run({QStringLiteral("RFS"), QStringLiteral("AUTONAME"), QStringLiteral("1000"),
                         QStringLiteral("SHA256"), QStringLiteral("BATCH"), dir.filePath(QStringLiteral("in.bin"))});
        QCOMPARE(split.exit, int(PeaToolOk));
        QVERIFY2(split.out.contains(QStringLiteral("Volumes: 3")), qPrintable(split.out));
        QVERIFY(split.out.contains(QStringLiteral("Everything is OK")));
        QCOMPARE(readFile(dir.filePath(QStringLiteral("in.bin.003"))), data.mid(2000));
        QVERIFY(QFileInfo::exists(dir.filePath(QStringLiteral("in.bin.check"))));

        Run join = run({QStringLiteral("RFJ"), dir.filePath(QStringLiteral("in.bin.001")), QStringLiteral("BATCH"),
                        QStringLiteral("AUTONAME")});
        QCOMPARE(join.exit, int(PeaToolOk));
        // in.bin is there: the joined file takes a free name.
        QCOMPARE(readFile(dir.filePath(QStringLiteral("in - 1.bin"))), data);
        QVERIFY2(join.out.contains(dir.filePath(QStringLiteral("in - 1.bin"))), qPrintable(join.out));
        QVERIFY(join.out.contains(QStringLiteral("Everything is OK")));

        // A damaged volume: joined anyway, reported, exit 2.
        QFile third(dir.filePath(QStringLiteral("in.bin.003")));
        QVERIFY(third.open(QIODevice::ReadWrite));
        third.write("x");
        third.close();
        join = run({QStringLiteral("RFJ"), dir.filePath(QStringLiteral("in.bin.001")), QStringLiteral("BATCH"),
                    dir.filePath(QStringLiteral("again.bin"))});
        QCOMPARE(join.exit, int(PeaToolError));
        QVERIFY2(join.out.contains(QStringLiteral("Volume 3: wrong tag")), qPrintable(join.out));
        QVERIFY(QFileInfo::exists(dir.filePath(QStringLiteral("again.bin"))));
    }

    void splitAndJoinBadCommandLines_data()
    {
        QTest::addColumn<QStringList>("arguments");
        const QString input = QStringLiteral(CEAZIP_TEST_DATA_DIR "/pea/keyfile.key");
        const QString output = QDir::tempPath() + QStringLiteral("/ceazip-tst-peatool-never");
        const QStringList good{QStringLiteral("RFS"), output, QStringLiteral("100"), QStringLiteral("CRC32"),
                               QStringLiteral("BATCH"), input};
        QStringList bad = good;
        bad[2] = QStringLiteral("ASK"); // Asks in pea's window; there is none.
        QTest::newRow("volume size") << bad;
        bad = good;
        bad[3] = QStringLiteral("EAX");
        QTest::newRow("check algorithm") << bad;
        bad = good;
        bad[4] = QStringLiteral("INTERACTIVE");
        QTest::newRow("mode") << bad;
        QTest::newRow("no input") << good.mid(0, 5);
        QTest::newRow("join, too few") << QStringList{QStringLiteral("RFJ"), input};
        QTest::newRow("join, mode") << QStringList{QStringLiteral("RFJ"), input, QStringLiteral("LOUD"), output};
    }

    void splitAndJoinBadCommandLines()
    {
        QFETCH(QStringList, arguments);
        const Run result = run(arguments);
        QCOMPARE(result.exit, int(PeaToolUsage));
        QVERIFY(!result.out.isEmpty());
        QVERIFY(!QFileInfo::exists(QDir::tempPath() + QStringLiteral("/ceazip-tst-peatool-never.001")));
    }

    void splitAndJoinFailures()
    {
        QTemporaryDir dir;
        // Missing input, and a join from a volume that is not the first.
        Run result = run({QStringLiteral("RFS"), QStringLiteral("AUTONAME"), QStringLiteral("10"),
                          QStringLiteral("CRC32"), QStringLiteral("BATCH"), dir.filePath(QStringLiteral("none"))});
        QCOMPARE(result.exit, int(PeaToolError));
        writeTo(dir.filePath(QStringLiteral("f.002")), "x");
        result = run({QStringLiteral("RFJ"), dir.filePath(QStringLiteral("f.002")), QStringLiteral("BATCH"),
                      QStringLiteral("AUTONAME")});
        QCOMPARE(result.exit, int(PeaToolError));
        QVERIFY(result.out.contains(QStringLiteral(".001")));
    }

    void checksFiles()
    {
        QTemporaryDir dir;
        writeTo(dir.filePath(QStringLiteral("nine.txt")), "123456789");
        QVERIFY(QDir(dir.path()).mkpath(QStringLiteral("sub/deeper")));
        writeTo(dir.filePath(QStringLiteral("sub/deeper/b.txt")), "123456789");
        const Run result = run({QStringLiteral("CHECK"), QStringLiteral("HEX"), QStringLiteral("CRC32"),
                                QStringLiteral("sha256"), QStringLiteral("ON"), dir.filePath(QStringLiteral("nine.txt")),
                                dir.filePath(QStringLiteral("sub"))});
        QCOMPARE(result.exit, int(PeaToolOk));
        const QString crc = QStringLiteral("CRC32: cbf43926");
        const QString sha =
            QStringLiteral("SHA256: 15e2b0d3c33891ebb0f1ef609ec419420c20e320ce94c65fbc8c3312448eb225");
        QVERIFY2(result.out.contains(dir.filePath(QStringLiteral("nine.txt"))), qPrintable(result.out));
        QVERIFY2(result.out.contains(dir.filePath(QStringLiteral("sub/deeper/b.txt"))), qPrintable(result.out));
        QCOMPARE(result.out.count(crc), 2);
        QCOMPARE(result.out.count(sha), 2);
        QVERIFY(result.out.contains(QStringLiteral("Files: 2")));
    }

    void checkReportsWhatItCannotRead()
    {
        // Not "Everything is OK" while a folder was left out.
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath(QStringLiteral("g/locked")));
        writeTo(dir.filePath(QStringLiteral("g/one")), "1");
        writeTo(dir.filePath(QStringLiteral("g/locked/two")), "2");
        QVERIFY(QFile::setPermissions(dir.filePath(QStringLiteral("g/locked")), QFileDevice::Permissions()));
        const Run result = run({QStringLiteral("CHECK"), QStringLiteral("HEX"), QStringLiteral("CRC32"),
                                QStringLiteral("ON"), dir.filePath(QStringLiteral("g"))});
        QFile::setPermissions(dir.filePath(QStringLiteral("g/locked")), QFileDevice::Permissions(0x7700));
        if (::geteuid() == 0)
            QSKIP("running as root: nothing is locked");
        QCOMPARE(result.exit, int(PeaToolWarning));
        QVERIFY2(result.out.contains(dir.filePath(QStringLiteral("g/locked"))), qPrintable(result.out));
        QVERIFY(!result.out.contains(QStringLiteral("Everything is OK")));
    }

    // Review finding: a name that is not UTF-8 was dropped without a word,
    // and the check said "Everything is OK".
    void checkReportsUndecodableNames()
    {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath(QStringLiteral("bad")));
        writeTo(dir.filePath(QStringLiteral("bad/ok.txt")), "1");
        const QByteArray raw = QFile::encodeName(dir.filePath(QStringLiteral("bad"))) + "/caf\xe9.txt";
        FILE *f = std::fopen(raw.constData(), "w");
        QVERIFY(f);
        std::fputs("x", f);
        std::fclose(f);
        const Run result = run({QStringLiteral("CHECK"), QStringLiteral("HEX"), QStringLiteral("CRC32"),
                                QStringLiteral("ON"), dir.filePath(QStringLiteral("bad"))});
        QCOMPARE(result.exit, int(PeaToolWarning));
        QVERIFY(!result.out.contains(QStringLiteral("Everything is OK")));
        QVERIFY2(result.out.contains(QStringLiteral("caf")), qPrintable(result.out));

        // A pipe is skipped whatever its name, as pipes are (review
        // finding: one with such a name made a warning).
        QVERIFY(QDir(dir.path()).mkpath(QStringLiteral("piped")));
        writeTo(dir.filePath(QStringLiteral("piped/ok.txt")), "1");
        const QByteArray pipe = QFile::encodeName(dir.filePath(QStringLiteral("piped"))) + "/p\xe9pe";
        QCOMPARE(::mkfifo(pipe.constData(), 0600), 0);
        const Run piped = run({QStringLiteral("CHECK"), QStringLiteral("HEX"), QStringLiteral("CRC32"),
                               QStringLiteral("ON"), dir.filePath(QStringLiteral("piped"))});
        QCOMPARE(piped.exit, int(PeaToolOk));
    }

    void checkFollowsLinkedInputsOnly()
    {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath(QStringLiteral("real")));
        writeTo(dir.filePath(QStringLiteral("real/a.txt")), "123456789");
        QVERIFY(QFile::link(dir.filePath(QStringLiteral("real")), dir.filePath(QStringLiteral("linked"))));
        // A pipe in the folder is not read: it would wait for a writer.
        QCOMPARE(::mkfifo(QFile::encodeName(dir.filePath(QStringLiteral("real/pipe"))).constData(), 0600), 0);
        const Run result = run({QStringLiteral("CHECK"), QStringLiteral("HEX"), QStringLiteral("CRC32"),
                                QStringLiteral("ON"), dir.filePath(QStringLiteral("linked"))});
        QCOMPARE(result.exit, int(PeaToolOk));
        QVERIFY2(result.out.contains(QStringLiteral("CRC32: cbf43926")), qPrintable(result.out));
        QVERIFY(result.out.contains(QStringLiteral("Files: 1")));
    }

    void checkNeverRemovesWhatIsThere()
    {
        // A dangling link named SHA256.txt is the user's: kept, and the
        // hash file goes beside it.
        QTemporaryDir dir;
        writeTo(dir.filePath(QStringLiteral("q")), "123456789");
        QVERIFY(QFile::link(dir.filePath(QStringLiteral("gone")), dir.filePath(QStringLiteral("SHA256.txt"))));
        const Run result = run({QStringLiteral("CHECK"), QStringLiteral("HEX"), QStringLiteral("SHA256SAVE"),
                                QStringLiteral("ON"), dir.filePath(QStringLiteral("q"))});
        QCOMPARE(result.exit, int(PeaToolOk));
        QVERIFY(QFileInfo(dir.filePath(QStringLiteral("SHA256.txt"))).isSymLink());
        QVERIFY(readFile(dir.filePath(QStringLiteral("SHA256 - 1.txt"))).endsWith("  q\n"));
    }

    void checkSavesHashFiles_data()
    {
        QTest::addColumn<QString>("algorithm");
        QTest::addColumn<QString>("file");
        QTest::addColumn<QByteArray>("contents");
        // As pea writes them: sum files, and CRC32 with the size.
        QTest::newRow("crc32") << "CRC32SAVE" << "CRC32.txt" << QByteArray("cbf43926 9 nine.txt\n");
        QTest::newRow("md5") << "MD5SAVE" << "MD5.txt" << QByteArray("25f9e794323b453885f5181f1b624d0b  nine.txt\n");
        QTest::newRow("sha256")
            << "SHA256SAVE" << "SHA256.txt"
            << QByteArray("15e2b0d3c33891ebb0f1ef609ec419420c20e320ce94c65fbc8c3312448eb225  nine.txt\n");
    }

    void checkSavesHashFiles()
    {
        QFETCH(QString, algorithm);
        QFETCH(QString, file);
        QFETCH(QByteArray, contents);
        QTemporaryDir dir;
        writeTo(dir.filePath(QStringLiteral("nine.txt")), "123456789");
        const QStringList arguments{QStringLiteral("CHECK"), QStringLiteral("HEX"), algorithm, QStringLiteral("ON"),
                                    dir.filePath(QStringLiteral("nine.txt"))};
        Run result = run(arguments);
        QCOMPARE(result.exit, int(PeaToolOk));
        QCOMPARE(readFile(dir.filePath(file)), contents);
        // Not overwritten: the next one takes a free name.
        result = run(arguments);
        QCOMPARE(result.exit, int(PeaToolOk));
        QCOMPARE(readFile(dir.filePath(file.chopped(4) + QStringLiteral(" - 1.txt"))), contents);
        QCOMPARE(readFile(dir.filePath(file)), contents);
    }

    void checkSavesAsPeazip_data() { checkSavesHashFiles_data(); }

    void checkSavesAsPeazip()
    {
        const QString peazip = QStandardPaths::findExecutable(QStringLiteral("pea"));
        if (peazip.isEmpty())
            QSKIP("PeaZip's pea is not installed");
        QFETCH(QString, algorithm);
        QFETCH(QString, file);
        QTemporaryDir ours;
        QTemporaryDir theirs;
        QByteArray data;
        for (int i = 0; i < 100000; ++i)
            data += char(i * 13);
        writeTo(ours.filePath(QStringLiteral("data.bin")), data);
        writeTo(theirs.filePath(QStringLiteral("data.bin")), data);
        QCOMPARE(run({QStringLiteral("CHECK"), QStringLiteral("HEX"), algorithm, QStringLiteral("ON"),
                      ours.filePath(QStringLiteral("data.bin"))})
                     .exit,
                 int(PeaToolOk));
        QProcess pea;
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
        pea.setProcessEnvironment(env);
        pea.setWorkingDirectory(theirs.path());
        pea.start(peazip, {QStringLiteral("CHECK"), QStringLiteral("HEX"), algorithm, QStringLiteral("ON"),
                           theirs.filePath(QStringLiteral("data.bin"))});
        QVERIFY(pea.waitForFinished(30000));
        QCOMPARE(readFile(ours.filePath(file)), readFile(theirs.filePath(file)));
    }

    void comparesFiles()
    {
        QTemporaryDir dir;
        writeTo(dir.filePath(QStringLiteral("a")), "hello");
        writeTo(dir.filePath(QStringLiteral("b")), "hello");
        writeTo(dir.filePath(QStringLiteral("c")), "jelly!");
        Run result = run({QStringLiteral("COMPARE"), dir.filePath(QStringLiteral("a")), dir.filePath(QStringLiteral("b"))});
        QCOMPARE(result.exit, int(PeaToolOk));
        QVERIFY2(result.out.contains(QStringLiteral("The files are identical")), qPrintable(result.out));
        result = run({QStringLiteral("COMPARE"), dir.filePath(QStringLiteral("a")), dir.filePath(QStringLiteral("c"))});
        QCOMPARE(result.exit, int(PeaToolOk));
        QVERIFY2(result.out.contains(QStringLiteral("The files differ")), qPrintable(result.out));
        QVERIFY(result.out.contains(QStringLiteral("2 different byte(s)")));
        // Counted from 1, as PeaZip and cmp (review finding).
        QVERIFY(result.out.contains(QStringLiteral("first at byte 1")));
        QVERIFY(result.out.contains(QStringLiteral("sizes differ: 5 and 6 bytes")));
        result = run({QStringLiteral("COMPARE"), dir.filePath(QStringLiteral("a")), dir.filePath(QStringLiteral("none"))});
        QCOMPARE(result.exit, int(PeaToolError));
    }

    void checkAndCompareBadCommandLines_data()
    {
        QTest::addColumn<QStringList>("arguments");
        const QString input = QStringLiteral(CEAZIP_TEST_DATA_DIR "/pea/keyfile.key");
        QTest::newRow("check, mode") << QStringList{"CHECK", "BIN", "CRC32", "ON", input};
        QTest::newRow("check, no algorithm") << QStringList{"CHECK", "HEX", "ON", input};
        QTest::newRow("check, unknown algorithm") << QStringList{"CHECK", "HEX", "CRC99", "ON", input};
        QTest::newRow("check, no ON") << QStringList{"CHECK", "HEX", "CRC32", input};
        QTest::newRow("check, no input") << QStringList{"CHECK", "HEX", "CRC32", "ON"};
        QTest::newRow("compare, one file") << QStringList{"COMPARE", input};
    }

    void checkAndCompareBadCommandLines()
    {
        QFETCH(QStringList, arguments);
        const Run result = run(arguments);
        QCOMPARE(result.exit, int(PeaToolUsage));
        QVERIFY(!result.out.isEmpty());
    }

    // CHECK and WIPE read their inputs from a list too, as PEA does.
    void checkAndWipeReadListFiles()
    {
        QTemporaryDir dir;
        writeTo(dir.filePath(QStringLiteral("nine.txt")), "123456789");
        writeTo(dir.filePath(QStringLiteral("é b.txt")), "123456789");
        writeTo(dir.filePath(QStringLiteral("list")),
                (dir.filePath(QStringLiteral("nine.txt")) + QLatin1Char('\n') + dir.filePath(QStringLiteral("é b.txt"))
                 + QLatin1Char('\n')).toUtf8());
        Run result = run({QStringLiteral("CHECK"), QStringLiteral("HEX"), QStringLiteral("CRC32"), QStringLiteral("ON"),
                          QStringLiteral("FROMFILE"), dir.filePath(QStringLiteral("list"))});
        QCOMPARE(result.exit, int(PeaToolOk));
        QCOMPARE(result.out.count(QStringLiteral("CRC32: cbf43926")), 2);
        result = run({QStringLiteral("WIPE"), QStringLiteral("FAST"), QStringLiteral("FROMFILE"),
                      dir.filePath(QStringLiteral("list"))});
        QCOMPARE(result.exit, int(PeaToolOk));
        QVERIFY(!QFileInfo::exists(dir.filePath(QStringLiteral("é b.txt"))));
        QVERIFY(QFileInfo::exists(dir.filePath(QStringLiteral("list"))));
    }

    // Review finding: "WIPE MEDIUM fromfile notes" took a file named
    // fromfile for the keyword, which PeaZip writes in capitals only.
    void fromFileIsCapitalsOnly()
    {
        QTemporaryDir dir;
        writeTo(dir.filePath(QStringLiteral("fromfile")), "secret");
        writeTo(dir.filePath(QStringLiteral("notes")), "secret");
        writeTo(dir.filePath(QStringLiteral("kept.txt")), "kept");
        Run result = run({QStringLiteral("WIPE"), QStringLiteral("QUICK"), dir.filePath(QStringLiteral("fromfile")),
                          dir.filePath(QStringLiteral("notes"))});
        QCOMPARE(result.exit, int(PeaToolOk));
        QCOMPARE(QDir(dir.path()).entryList(QDir::AllEntries | QDir::NoDotAndDotDot), QStringList{"kept.txt"});
        // Relative names, as a script would give them.
        writeTo(dir.filePath(QStringLiteral("fromfile")), "secret");
        writeTo(dir.filePath(QStringLiteral("notes")), "123456789");
        const QString saved = QDir::currentPath();
        QVERIFY(QDir::setCurrent(dir.path()));
        result = run({QStringLiteral("CHECK"), QStringLiteral("HEX"), QStringLiteral("CRC32"), QStringLiteral("ON"),
                      QStringLiteral("fromfile"), QStringLiteral("notes")});
        QVERIFY(QDir::setCurrent(saved));
        QCOMPARE(result.exit, int(PeaToolOk));
        QVERIFY2(result.out.contains(QStringLiteral("CRC32: cbf43926")), qPrintable(result.out));
        QVERIFY2(!result.out.contains(QStringLiteral("could not be read")), qPrintable(result.out));
        QVERIFY(QDir::setCurrent(dir.path()));
        result = run({QStringLiteral("WIPE"), QStringLiteral("MEDIUM"), QStringLiteral("fromfile"), QStringLiteral("notes")});
        QVERIFY(QDir::setCurrent(saved));
        QCOMPARE(result.exit, int(PeaToolOk));
        QCOMPARE(QDir(dir.path()).entryList(QDir::AllEntries | QDir::NoDotAndDotDot), QStringList{"kept.txt"});
    }

    void wipesFiles()
    {
        QTemporaryDir dir;
        writeTo(dir.filePath(QStringLiteral("a.txt")), "secret");
        QVERIFY(QDir(dir.path()).mkpath(QStringLiteral("f/g")));
        writeTo(dir.filePath(QStringLiteral("f/g/b.txt")), "secret");
        writeTo(dir.filePath(QStringLiteral("kept.txt")), "kept");
        Run result = run({QStringLiteral("WIPE"), QStringLiteral("FAST"), dir.filePath(QStringLiteral("a.txt")),
                          dir.filePath(QStringLiteral("f"))});
        QCOMPARE(result.exit, int(PeaToolOk));
        QVERIFY2(result.out.contains(QStringLiteral("Deleted: 2 file(s), 2 folder(s)")), qPrintable(result.out));
        QCOMPARE(QDir(dir.path()).entryList(QDir::AllEntries | QDir::NoDotAndDotDot), QStringList{"kept.txt"});
        // Something missing: the rest goes, exit 2 when nothing could.
        result = run({QStringLiteral("WIPE"), QStringLiteral("QUICK"), dir.filePath(QStringLiteral("none"))});
        QCOMPARE(result.exit, int(PeaToolError));
        result = run({QStringLiteral("WIPE"), QStringLiteral("ZERO"), dir.filePath(QStringLiteral("none")),
                      dir.filePath(QStringLiteral("kept.txt"))});
        QCOMPARE(result.exit, int(PeaToolWarning));
        QVERIFY(!QFileInfo::exists(dir.filePath(QStringLiteral("kept.txt"))));
    }

    void wipeBadCommandLines_data()
    {
        QTest::addColumn<QStringList>("arguments");
        QTest::newRow("level") << QStringList{"WIPE", "SOMEWHAT", "/nonexistent"};
        QTest::newRow("nothing") << QStringList{"WIPE", "QUICK"};
    }

    void wipeBadCommandLines()
    {
        QFETCH(QStringList, arguments);
        const Run result = run(arguments);
        QCOMPARE(result.exit, int(PeaToolUsage));
        QVERIFY(!result.out.isEmpty());
    }

    void peaBadCommandLines_data()
    {
        QTest::addColumn<QStringList>("arguments");
        const QString input = QStringLiteral(CEAZIP_TEST_DATA_DIR "/pea/keyfile.key");
        // Valid but for the one changed: nothing is written.
        const QString output = QDir::tempPath() + QStringLiteral("/ceazip-tst-peatool-never");
        const QStringList good{QStringLiteral("PEA"), output, QStringLiteral("0"),
                               QStringLiteral("PCOMPRESS2"), QStringLiteral("CRC32"), QStringLiteral("CRC32"),
                               QStringLiteral("CRC32"), QStringLiteral("BATCH"), QStringLiteral("FROMCL"), input};
        QStringList bad = good;
        bad[3] = QStringLiteral("PCOMPRESS9");
        QTest::newRow("compression") << bad;
        bad = good;
        bad[6] = QStringLiteral("TRIATS256"); // Multipliers go to 255 (PeaZip offers 250).
        QTest::newRow("multiplier") << bad;
        bad = good;
        bad[5] = QStringLiteral("EAX256"); // Not for objects.
        QTest::newRow("object algorithm") << bad;
        bad = good;
        bad[2] = QStringLiteral("lots");
        QTest::newRow("volume size") << bad;
        bad = good;
        bad[8] = QStringLiteral("FROMHAT");
        QTest::newRow("input method") << bad;
        QTest::newRow("no inputs") << good.mid(0, 9);
        QTest::newRow("too few") << good.mid(0, 5);
        bad = good;
        bad[1] = QStringLiteral("/nonexistent-dir/x");
        QTest::newRow("output folder missing") << bad;
    }

    void peaBadCommandLines()
    {
        QFETCH(QStringList, arguments);
        const Run result = run(arguments);
        QCOMPARE(result.exit, int(PeaToolUsage));
        QVERIFY(!result.out.isEmpty());
    }

    void badCommandLines_data()
    {
        QTest::addColumn<QStringList>("arguments");
        const QString archive = fixture(QStringLiteral("algo-CRC32.pea"));
        QTest::newRow("nothing") << QStringList();
        QTest::newRow("unknown command") << QStringList{QStringLiteral("PEA"), archive};
        QTest::newRow("too few") << QStringList{QStringLiteral("UNPEA"), archive};
        QTest::newRow("missing archive")
            << unpea(QStringLiteral("/nonexistent/x.pea"), QStringLiteral("AUTONAME"));
        QStringList setDate = unpea(archive, QStringLiteral("AUTONAME"));
        setDate[3] = QStringLiteral("SETDATE"); // Not supported by pea either.
        QTest::newRow("setdate") << setDate;
        QStringList mode = unpea(archive, QStringLiteral("AUTONAME"));
        mode[5] = QStringLiteral("EXTRACT2NOWHERE");
        QTest::newRow("mode") << mode;
        QTest::newRow("output folder missing")
            << unpea(archive, QStringLiteral("/nonexistent/folder/result"));
    }

    void badCommandLines()
    {
        QFETCH(QStringList, arguments);
        const Run result = run(arguments);
        QCOMPARE(result.exit, int(PeaToolUsage));
        // On stdout: CeaZip's task window shows it, and reads stderr for
        // progress only.
        QVERIFY(!result.out.isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestPeaTool)
#include "tst_peatool.moc"
