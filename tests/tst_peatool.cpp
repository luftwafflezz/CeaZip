// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: tests for ceazip-pea, PeaZip's "pea UNPEA" command line
// Copyright (C) 2026 _luftwaffle and CeaZip contributors

#include "pea/PeaTool.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTest>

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
